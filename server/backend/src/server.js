import 'dotenv/config';
import http from 'node:http';
import express from 'express';
import cors from 'cors';
import jwt from 'jsonwebtoken';
import bcrypt from 'bcryptjs';
import { WebSocketServer } from 'ws';
import { nanoid } from 'nanoid';
import mqtt from 'mqtt';

const app = express();
const server = http.createServer(app);
const wss = new WebSocketServer({ noServer: true });

const PORT = Number(process.env.PORT || 4000);
const JWT_SECRET = process.env.JWT_SECRET || 'dev-secret';
const ADMIN_USER = process.env.ADMIN_USER || 'admin';
const ADMIN_PASSWORD = process.env.ADMIN_PASSWORD || 'admin';
const ADMIN_PASSWORD_HASH = bcrypt.hashSync(ADMIN_PASSWORD, 10);
const MAX_LOGS = 250;
const MAX_POINTS_PER_SENSOR = 120;

const initialTopics = (process.env.MQTT_TOPICS || 'home/#,devices/#,sensors/#')
  .split(',')
  .map((topic) => topic.trim())
  .filter(Boolean);

const store = {
  devices: new Map(),
  sensors: new Map(),
  logs: [],
  subscriptions: new Set(initialTopics),
  rules: [],
  mqttConfig: {
    url: process.env.MQTT_URL || 'mqtt://localhost:1883',
    username: process.env.MQTT_USERNAME || '',
    password: process.env.MQTT_PASSWORD || '',
    clientId: process.env.MQTT_CLIENT_ID || `iot-monitor-${nanoid(8)}`
  },
  mqttStatus: {
    connected: false,
    broker: process.env.MQTT_URL || 'mqtt://localhost:1883',
    lastError: null,
    lastConnectedAt: null
  }
};

let mqttClient = null;
const clients = new Set();

app.use(cors());
app.use(express.json({ limit: '1mb' }));

function serializeDevice(device) {
  return {
    ...device,
    lastSeen: device.lastSeen ? new Date(device.lastSeen).toISOString() : null
  };
}

function serializeState() {
  return {
    mqttStatus: store.mqttStatus,
    subscriptions: [...store.subscriptions],
    devices: [...store.devices.values()].map(serializeDevice),
    sensors: Object.fromEntries([...store.sensors.entries()]),
    logs: store.logs,
    rules: store.rules
  };
}

function logEvent(direction, topic, payload, meta = {}) {
  const entry = {
    id: nanoid(),
    ts: new Date().toISOString(),
    direction,
    topic,
    payload: typeof payload === 'string' ? payload : JSON.stringify(payload),
    ...meta
  };
  store.logs.unshift(entry);
  store.logs = store.logs.slice(0, MAX_LOGS);
  broadcast({ type: 'log', data: entry });
}

function broadcast(message) {
  const text = JSON.stringify(message);
  for (const ws of clients) {
    if (ws.readyState === 1) ws.send(text);
  }
}

function parsePayload(buffer) {
  const text = buffer.toString();
  try {
    return { raw: text, json: JSON.parse(text) };
  } catch {
    return { raw: text, json: null };
  }
}

function topicToDevice(topic) {
  const parts = topic.split('/').filter(Boolean);
  const metric = parts.at(-1) || 'value';
  const deviceId = parts.slice(0, -1).join('/') || topic;
  const group = parts.length > 2 ? parts.slice(0, -2).join('/') : parts[0] || 'ungrouped';
  const name = parts.length > 1 ? parts.at(-2) : topic;
  return { deviceId, group, name, metric };
}

function coerceState(payload, metric) {
  const value = payload.json ?? payload.raw;
  if (payload.json && typeof payload.json === 'object' && !Array.isArray(payload.json)) {
    const json = payload.json;
    if ('state' in json) return String(json.state).toLowerCase();
    if ('on' in json) return json.on ? 'on' : 'off';
    if ('value' in json) return json.value;
    if (metric in json) return json[metric];
  }

  const normalized = String(payload.raw).trim().toLowerCase();
  if (['on', 'off', 'online', 'offline', 'open', 'closed'].includes(normalized)) return normalized;
  const number = Number(normalized);
  return Number.isFinite(number) ? number : payload.raw;
}

function extractSensorValues(payload, metric, state) {
  const values = [];
  if (typeof state === 'number') values.push([metric, state]);
  if (payload.json && typeof payload.json === 'object' && !Array.isArray(payload.json)) {
    for (const [key, value] of Object.entries(payload.json)) {
      if (typeof value === 'number') values.push([key, value]);
    }
  }
  return values;
}

function rememberSensor(deviceId, metric, value) {
  const key = `${deviceId}/${metric}`;
  const series = store.sensors.get(key) || [];
  series.push({ ts: new Date().toISOString(), value });
  store.sensors.set(key, series.slice(-MAX_POINTS_PER_SENSOR));
}

function upsertDeviceFromMessage(topic, payload) {
  const { deviceId, group, name, metric } = topicToDevice(topic);
  const current = store.devices.get(deviceId) || {
    id: deviceId,
    name,
    group,
    topicBase: deviceId,
    state: 'unknown',
    metrics: {},
    lastPayload: '',
    lastSeen: null,
    online: true
  };

  const state = coerceState(payload, metric);
  current.metrics[metric] = state;
  current.state = metric.match(/state|status|power|switch/i) ? String(state) : current.state;
  if (current.state === 'unknown' && ['on', 'off', 'online', 'offline'].includes(String(state))) {
    current.state = String(state);
  }
  current.lastPayload = payload.raw;
  current.lastSeen = Date.now();
  current.online = true;
  store.devices.set(deviceId, current);

  for (const [sensorMetric, value] of extractSensorValues(payload, metric, state)) {
    rememberSensor(deviceId, sensorMetric, value);
  }

  evaluateRules(current);
  broadcast({ type: 'device', data: serializeDevice(current) });
  broadcast({ type: 'sensors', data: Object.fromEntries(store.sensors) });
}

function evaluateRules(device) {
  for (const rule of store.rules.filter((item) => item.enabled)) {
    const value = device.metrics[rule.metric];
    if (typeof value !== 'number') continue;

    const pass =
      (rule.operator === '>' && value > rule.threshold) ||
      (rule.operator === '<' && value < rule.threshold) ||
      (rule.operator === '>=' && value >= rule.threshold) ||
      (rule.operator === '<=' && value <= rule.threshold) ||
      (rule.operator === '==' && value === rule.threshold);

    if (pass && mqttClient?.connected) {
      mqttClient.publish(rule.actionTopic, rule.actionPayload, { qos: 0, retain: false });
      logEvent('rule', rule.actionTopic, rule.actionPayload, { ruleId: rule.id });
    }
  }
}

function connectMqtt(config = store.mqttConfig) {
  if (mqttClient) {
    mqttClient.end(true);
    mqttClient = null;
  }

  store.mqttConfig = {
    ...store.mqttConfig,
    ...config,
    clientId: config.clientId || `iot-monitor-${nanoid(8)}`
  };
  store.mqttStatus = {
    connected: false,
    broker: store.mqttConfig.url,
    lastError: null,
    lastConnectedAt: store.mqttStatus.lastConnectedAt
  };
  broadcast({ type: 'mqttStatus', data: store.mqttStatus });

  mqttClient = mqtt.connect(store.mqttConfig.url, {
    clientId: store.mqttConfig.clientId,
    username: store.mqttConfig.username || undefined,
    password: store.mqttConfig.password || undefined,
    reconnectPeriod: 2500,
    clean: true
  });

  mqttClient.on('connect', () => {
    store.mqttStatus = {
      connected: true,
      broker: store.mqttConfig.url,
      lastError: null,
      lastConnectedAt: new Date().toISOString()
    };
    for (const topic of store.subscriptions) mqttClient.subscribe(topic);
    logEvent('system', '$mqtt/connect', `Connected to ${store.mqttConfig.url}`);
    broadcast({ type: 'mqttStatus', data: store.mqttStatus });
  });

  mqttClient.on('message', (topic, buffer) => {
    const payload = parsePayload(buffer);
    logEvent('in', topic, payload.raw);
    upsertDeviceFromMessage(topic, payload);
  });

  mqttClient.on('error', (error) => {
    store.mqttStatus = {
      ...store.mqttStatus,
      connected: false,
      lastError: error.message
    };
    logEvent('system', '$mqtt/error', error.message);
    broadcast({ type: 'mqttStatus', data: store.mqttStatus });
  });

  mqttClient.on('close', () => {
    store.mqttStatus = { ...store.mqttStatus, connected: false };
    broadcast({ type: 'mqttStatus', data: store.mqttStatus });
  });
}

function requireAuth(req, res, next) {
  const header = req.headers.authorization || '';
  const token = header.startsWith('Bearer ') ? header.slice(7) : '';
  try {
    req.user = jwt.verify(token, JWT_SECRET);
    next();
  } catch {
    res.status(401).json({ error: 'Unauthorized' });
  }
}

app.get('/health', (_req, res) => {
  res.json({ ok: true, mqtt: store.mqttStatus.connected });
});

app.post('/api/auth/login', (req, res) => {
  const { username, password } = req.body || {};
  if (username === ADMIN_USER && bcrypt.compareSync(password || '', ADMIN_PASSWORD_HASH)) {
    const token = jwt.sign({ username }, JWT_SECRET, { expiresIn: '8h' });
    res.json({ token, user: { username } });
    return;
  }
  res.status(401).json({ error: 'Invalid username or password' });
});

app.use('/api', requireAuth);

app.get('/api/state', (_req, res) => res.json(serializeState()));

app.post('/api/mqtt/config', (req, res) => {
  const { url, username = '', password = '', clientId } = req.body || {};
  if (!url) return res.status(400).json({ error: 'MQTT broker URL is required' });
  connectMqtt({ url, username, password, clientId });
  res.json({ mqttStatus: store.mqttStatus, mqttConfig: { ...store.mqttConfig, password: '' } });
});

app.get('/api/mqtt/config', (_req, res) => {
  res.json({ ...store.mqttConfig, password: '' });
});

app.post('/api/subscribe', (req, res) => {
  const { topic } = req.body || {};
  if (!topic) return res.status(400).json({ error: 'Topic is required' });
  store.subscriptions.add(topic);
  if (mqttClient?.connected) mqttClient.subscribe(topic);
  logEvent('system', '$mqtt/subscribe', topic);
  broadcast({ type: 'subscriptions', data: [...store.subscriptions] });
  res.status(201).json({ subscriptions: [...store.subscriptions] });
});

app.delete('/api/subscribe', (req, res) => {
  const { topic } = req.body || {};
  if (!topic) return res.status(400).json({ error: 'Topic is required' });
  store.subscriptions.delete(topic);
  if (mqttClient?.connected) mqttClient.unsubscribe(topic);
  broadcast({ type: 'subscriptions', data: [...store.subscriptions] });
  res.json({ subscriptions: [...store.subscriptions] });
});

app.post('/api/publish', (req, res) => {
  const { topic, payload, retain = false, qos = 0 } = req.body || {};
  if (!topic) return res.status(400).json({ error: 'Topic is required' });
  if (!mqttClient?.connected) return res.status(503).json({ error: 'MQTT broker is not connected' });
  const message = typeof payload === 'string' ? payload : JSON.stringify(payload ?? '');
  mqttClient.publish(topic, message, { retain, qos: Number(qos) || 0 });
  logEvent('out', topic, message);
  res.status(202).json({ ok: true });
});

app.post('/api/devices/:id/control', (req, res) => {
  const device = store.devices.get(req.params.id);
  const { command = 'set', value = 'on', topic } = req.body || {};
  const controlTopic = topic || `${req.params.id}/${command}`;
  if (!mqttClient?.connected) return res.status(503).json({ error: 'MQTT broker is not connected' });
  mqttClient.publish(controlTopic, String(value));
  logEvent('out', controlTopic, String(value));
  res.status(202).json({ ok: true, device: device ? serializeDevice(device) : null });
});

app.post('/api/rules', (req, res) => {
  const rule = {
    id: nanoid(),
    name: req.body.name || 'Automation rule',
    metric: req.body.metric || 'temperature',
    operator: req.body.operator || '>',
    threshold: Number(req.body.threshold || 0),
    actionTopic: req.body.actionTopic,
    actionPayload: String(req.body.actionPayload ?? 'on'),
    enabled: req.body.enabled !== false
  };
  if (!rule.actionTopic) return res.status(400).json({ error: 'Action topic is required' });
  store.rules.push(rule);
  broadcast({ type: 'rules', data: store.rules });
  res.status(201).json(rule);
});

app.patch('/api/rules/:id', (req, res) => {
  const rule = store.rules.find((item) => item.id === req.params.id);
  if (!rule) return res.status(404).json({ error: 'Rule not found' });
  Object.assign(rule, req.body);
  if ('threshold' in req.body) rule.threshold = Number(req.body.threshold);
  broadcast({ type: 'rules', data: store.rules });
  res.json(rule);
});

server.on('upgrade', (request, socket, head) => {
  const url = new URL(request.url, `http://${request.headers.host}`);
  const token = url.searchParams.get('token');
  try {
    jwt.verify(token, JWT_SECRET);
    wss.handleUpgrade(request, socket, head, (ws) => wss.emit('connection', ws));
  } catch {
    socket.destroy();
  }
});

wss.on('connection', (ws) => {
  clients.add(ws);
  ws.send(JSON.stringify({ type: 'snapshot', data: serializeState() }));
  ws.on('close', () => clients.delete(ws));
});

connectMqtt();

server.listen(PORT, () => {
  console.log(`IoT MQTT monitor API listening on http://localhost:${PORT}`);
});
