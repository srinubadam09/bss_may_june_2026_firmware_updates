import re

log_path = r"C:\Users\srinu\.gemini\antigravity\brain\46bf611d-4e9e-45be-938f-48aa62bd8640\.system_generated\logs\overview.txt"
with open(log_path, 'r', encoding='utf-8') as f:
    log_content = f.read()

files_to_find = ['button.ino', 'meanfilter.h', 'offlineTimer.ino', 'relay.ino', 'bs_esp.ino', 'plug.ino']

for file_name in files_to_find:
    print(f"--- Extracting {file_name} ---")
    # Find the first file path occurrence
    pattern = r"File Path: `file:///[^`]*" + re.escape(file_name) + r"`\n.*?Showing lines \d+ to \d+\n(.*?)The above content"
    matches = re.finditer(pattern, log_content, re.DOTALL)
    for match in matches:
        content = match.group(1)
        with open(f"{file_name}_original.txt", "w", encoding='utf-8') as out:
            out.write(content)
        print(f"Extracted {file_name} to {file_name}_original.txt")
        break
