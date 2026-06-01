import { useEffect, useMemo, useState } from 'react';
import {
  Activity,
  Bell,
  Cpu,
  Lightbulb,
  Lock,
  Moon,
  PlugZap,
  Radio,
  Search,
  Send,
  Settings,
  SlidersHorizontal,
  Sun,
  TerminalSquare,
  ToggleLeft,
  ToggleRight,
  Wifi,
  WifiOff
} from 'lucide-react';
import {
  CartesianGrid,
  Line,
  LineChart,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis
} from 'recharts';

const API_URL = import.meta.env.VITE_API_URL || 'http://localhost:4000';
const WS_URL = API_URL.replace(/^http/, 'ws');

function api(path, token, options = {}) {
  return fetch(`${API_URL}${path}`, {
    ...options,
    headers: {
      'Content-Type': 'application/json',
      ...(token ? { Authorization: `Bearer ${token}` } : {}),
      ...(options.headers || {})
    }
  }).then(async (response) => {
    const body = await response.json().catch(() => ({}));
    if (!response.ok) throw new Error(body.error || response.statusText);
    return body;
  });
}

function Login({ onLogin }) {
  const [form, setForm] = useState({ username: 'admin', password: 'admin' });
  const [error, setError] = useState('');

  async function submit(event) {
    event.preventDefault();
    setError('');
    try {
      const result = await api('/api/auth/login', null, {
        method: 'POST',
        body: JSON.stringify(form)
      });
      onLogin(result.token);
    } catch (err) {
      setError(err.message);
    }
  }

  return (
    <main className="login-screen">
      <form className="login-panel" onSubmit={submit}>
        <div className="brand-mark">
          <Radio size={30} />
        </div>
        <h1>IoT MQTT Monitor</h1>
        <p>Sign in to watch devices, publish controls, and tune broker settings.</p>
        <label>
          Username
          <input
            value={form.username}
            onChange={(event) => setForm({ ...form, username: event.target.value })}
            autoComplete="username"
          />
        </label>
        <label>
          Password
          <input
            type="password"
            value={form.password}
            onChange={(event) => setForm({ ...form, password: event.target.value })}
            autoComplete="current-password"
          />
        </label>
        {error && <div className="error">{error}</div>}
        <button className="primary" type="submit">
          <Lock size={18} /> Login
        </button>
      </form>
    </main>
  );
}

function Header({ connected, broker, theme, setTheme }) {
  return (
    <header className="topbar">
      <div>
        <span className="eyebrow">MQTT Control Center</span>
        <h1>IoT Monitoring Dashboard</h1>
      </div>
      <div className="header-actions">
        <span className={`connection ${connected ? 'ok' : 'bad'}`}>
          {connected ? <Wifi size={17} /> : <WifiOff size={17} />}
          {connected ? 'Connected' : 'Disconnected'}
        </span>
        <span className="broker">{broker}</span>
        <button
          className="icon-button"
          title="Toggle theme"
          onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')}
        >
          {theme === 'dark' ? <Sun size={18} /> : <Moon size={18} />}
        </button>
      </div>
    </header>
  );
}

function DeviceCard({ device, token }) {
  const [busy, setBusy] = useState(false);
  const isOn = ['on', 'online', 'open', 'true'].includes(String(device.state).toLowerCase());
  const metrics = Object.entries(device.metrics || {});

  async function control(value) {
    setBusy(true);
    try {
      await api(`/api/devices/${encodeURIComponent(device.id)}/control`, token, {
        method: 'POST',
        body: JSON.stringify({ command: 'set', value })
      });
    } finally {
      setBusy(false);
    }
  }

  return (
    <article className="device-card">
      <div className="device-head">
        <div>
          <span className="group-label">{device.group}</span>
          <h3>{device.name}</h3>
        </div>
        <span className={`status-dot ${device.online ? 'online' : ''}`} title="Device status" />
      </div>
      <button className={`switch ${isOn ? 'on' : ''}`} disabled={busy} onClick={() => control(isOn ? 'off' : 'on')}>
        {isOn ? <ToggleRight size={38} /> : <ToggleLeft size={38} />}
        <span>{String(device.state || 'unknown')}</span>
      </button>
      <div className="metrics">
        {metrics.slice(0, 5).map(([key, value]) => (
          <div key={key}>
            <span>{key}</span>
            <strong>{String(value)}</strong>
          </div>
        ))}
      </div>
      <small>{device.id}</small>
    </article>
  );
}

function Charts({ sensors }) {
  const series = Object.entries(sensors || {}).slice(0, 4);
  if (!series.length) {
    return (
      <section className="panel chart-panel">
        <div className="panel-title">
          <Activity size={18} /> Sensor Graphs
        </div>
        <div className="empty">Waiting for numeric sensor payloads.</div>
      </section>
    );
  }

  return (
    <section className="panel chart-panel">
      <div className="panel-title">
        <Activity size={18} /> Sensor Graphs
      </div>
      <div className="chart-grid">
        {series.map(([name, points]) => (
          <div className="chart" key={name}>
            <h3>{name}</h3>
            <ResponsiveContainer width="100%" height={190}>
              <LineChart data={points.map((point) => ({ ...point, time: new Date(point.ts).toLocaleTimeString() }))}>
                <CartesianGrid strokeDasharray="3 3" />
                <XAxis dataKey="time" minTickGap={24} />
                <YAxis width={38} />
                <Tooltip />
                <Line type="monotone" dataKey="value" stroke="var(--accent)" strokeWidth={2} dot={false} />
              </LineChart>
            </ResponsiveContainer>
          </div>
        ))}
      </div>
    </section>
  );
}

function BrokerSettings({ token, config, subscriptions, setToast }) {
  const [broker, setBroker] = useState(config || { url: 'mqtt://localhost:1883' });
  const [topic, setTopic] = useState('home/#');
  const [publish, setPublish] = useState({ topic: 'home/livingroom/light/set', payload: 'on' });

  useEffect(() => setBroker(config || broker), [config]);

  async function saveBroker(event) {
    event.preventDefault();
    await api('/api/mqtt/config', token, { method: 'POST', body: JSON.stringify(broker) });
    setToast('Broker settings saved');
  }

  async function subscribe(event) {
    event.preventDefault();
    await api('/api/subscribe', token, { method: 'POST', body: JSON.stringify({ topic }) });
    setToast(`Subscribed to ${topic}`);
  }

  async function publishMessage(event) {
    event.preventDefault();
    await api('/api/publish', token, { method: 'POST', body: JSON.stringify(publish) });
    setToast(`Published to ${publish.topic}`);
  }

  return (
    <section className="panel settings-panel">
      <div className="panel-title">
        <Settings size={18} /> Broker & Topics
      </div>
      <form className="settings-grid" onSubmit={saveBroker}>
        <label>
          Broker URL
          <input value={broker.url || ''} onChange={(event) => setBroker({ ...broker, url: event.target.value })} />
        </label>
        <label>
          Username
          <input value={broker.username || ''} onChange={(event) => setBroker({ ...broker, username: event.target.value })} />
        </label>
        <label>
          Password
          <input type="password" value={broker.password || ''} onChange={(event) => setBroker({ ...broker, password: event.target.value })} />
        </label>
        <button className="primary" type="submit">
          <PlugZap size={17} /> Connect
        </button>
      </form>
      <div className="topic-tools">
        <form onSubmit={subscribe}>
          <input value={topic} onChange={(event) => setTopic(event.target.value)} />
          <button type="submit">
            <Search size={17} /> Subscribe
          </button>
        </form>
        <form onSubmit={publishMessage}>
          <input value={publish.topic} onChange={(event) => setPublish({ ...publish, topic: event.target.value })} />
          <input value={publish.payload} onChange={(event) => setPublish({ ...publish, payload: event.target.value })} />
          <button type="submit">
            <Send size={17} /> Publish
          </button>
        </form>
      </div>
      <div className="chips">
        {subscriptions.map((item) => (
          <span key={item}>{item}</span>
        ))}
      </div>
    </section>
  );
}

function Logs({ logs }) {
  return (
    <section className="panel logs-panel">
      <div className="panel-title">
        <TerminalSquare size={18} /> Live MQTT Console
      </div>
      <div className="logs">
        {logs.slice(0, 80).map((entry) => (
          <div className={`log-row ${entry.direction}`} key={entry.id}>
            <time>{new Date(entry.ts).toLocaleTimeString()}</time>
            <span>{entry.direction}</span>
            <strong>{entry.topic}</strong>
            <code>{entry.payload}</code>
          </div>
        ))}
      </div>
    </section>
  );
}

function Rules({ token, setToast }) {
  const [rule, setRule] = useState({
    name: 'Hot room fan',
    metric: 'temperature',
    operator: '>',
    threshold: 28,
    actionTopic: 'home/livingroom/fan/set',
    actionPayload: 'on'
  });

  async function submit(event) {
    event.preventDefault();
    await api('/api/rules', token, { method: 'POST', body: JSON.stringify(rule) });
    setToast('Rule added');
  }

  return (
    <section className="panel">
      <div className="panel-title">
        <SlidersHorizontal size={18} /> Rules
      </div>
      <form className="rule-form" onSubmit={submit}>
        <input value={rule.name} onChange={(event) => setRule({ ...rule, name: event.target.value })} />
        <input value={rule.metric} onChange={(event) => setRule({ ...rule, metric: event.target.value })} />
        <select value={rule.operator} onChange={(event) => setRule({ ...rule, operator: event.target.value })}>
          <option>&gt;</option>
          <option>&lt;</option>
          <option>&gt;=</option>
          <option>&lt;=</option>
          <option>==</option>
        </select>
        <input type="number" value={rule.threshold} onChange={(event) => setRule({ ...rule, threshold: event.target.value })} />
        <input value={rule.actionTopic} onChange={(event) => setRule({ ...rule, actionTopic: event.target.value })} />
        <input value={rule.actionPayload} onChange={(event) => setRule({ ...rule, actionPayload: event.target.value })} />
        <button type="submit">
          <Bell size={17} /> Add
        </button>
      </form>
    </section>
  );
}

export default function App() {
  const [token, setToken] = useState(() => localStorage.getItem('iot-token'));
  const [state, setState] = useState({ devices: [], sensors: {}, logs: [], subscriptions: [], mqttStatus: {} });
  const [config, setConfig] = useState(null);
  const [theme, setTheme] = useState(() => localStorage.getItem('iot-theme') || 'dark');
  const [toast, setToast] = useState('');

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    localStorage.setItem('iot-theme', theme);
  }, [theme]);

  useEffect(() => {
    if (!token) return;
    localStorage.setItem('iot-token', token);
    api('/api/state', token).then(setState).catch(() => setToken(null));
    api('/api/mqtt/config', token).then(setConfig).catch(() => {});

    const ws = new WebSocket(`${WS_URL}?token=${encodeURIComponent(token)}`);
    ws.onmessage = (event) => {
      const message = JSON.parse(event.data);
      setState((current) => {
        if (message.type === 'snapshot') return message.data;
        if (message.type === 'device') {
          const others = current.devices.filter((device) => device.id !== message.data.id);
          return { ...current, devices: [...others, message.data] };
        }
        if (message.type === 'log') return { ...current, logs: [message.data, ...current.logs].slice(0, 250) };
        if (message.type === 'sensors') return { ...current, sensors: message.data };
        if (message.type === 'mqttStatus') return { ...current, mqttStatus: message.data };
        if (message.type === 'subscriptions') return { ...current, subscriptions: message.data };
        if (message.type === 'rules') return { ...current, rules: message.data };
        return current;
      });
    };
    return () => ws.close();
  }, [token]);

  useEffect(() => {
    if (!toast) return;
    const id = setTimeout(() => setToast(''), 2500);
    return () => clearTimeout(id);
  }, [toast]);

  const grouped = useMemo(() => {
    const groups = {};
    for (const device of state.devices || []) {
      groups[device.group] ||= [];
      groups[device.group].push(device);
    }
    return groups;
  }, [state.devices]);

  if (!token) return <Login onLogin={setToken} />;

  return (
    <main className="app-shell">
      <Header
        connected={state.mqttStatus?.connected}
        broker={state.mqttStatus?.broker}
        theme={theme}
        setTheme={setTheme}
      />
      <section className="stats">
        <div>
          <Cpu size={20} />
          <span>{state.devices?.length || 0}</span>
          <small>Devices</small>
        </div>
        <div>
          <Lightbulb size={20} />
          <span>{Object.keys(grouped).length}</span>
          <small>Groups</small>
        </div>
        <div>
          <Activity size={20} />
          <span>{Object.keys(state.sensors || {}).length}</span>
          <small>Sensor series</small>
        </div>
      </section>
      <section className="device-section">
        {Object.entries(grouped).map(([group, devices]) => (
          <div className="device-group" key={group}>
            <h2>{group}</h2>
            <div className="device-grid">
              {devices.map((device) => (
                <DeviceCard key={device.id} device={device} token={token} />
              ))}
            </div>
          </div>
        ))}
        {!state.devices?.length && <div className="empty large">Publish MQTT messages to subscribed topics to discover devices.</div>}
      </section>
      <Charts sensors={state.sensors} />
      <div className="two-column">
        <BrokerSettings
          token={token}
          config={config}
          subscriptions={state.subscriptions || []}
          setToast={setToast}
        />
        <Rules token={token} setToast={setToast} />
      </div>
      <Logs logs={state.logs || []} />
      {toast && <div className="toast">{toast}</div>}
    </main>
  );
}
