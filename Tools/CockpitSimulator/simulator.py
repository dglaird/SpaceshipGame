"""Local cockpit simulator. Run: python3 simulator.py, then visit printed URL."""
from __future__ import annotations
import argparse
import json
import math
import random
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).parent
OLED_ID = 'panel_5_1in_screen_1'
BUTTON_ID = 'panel_5_16mm_button_1'
LAMP_ID = 'panel_5_22mm_light_1'
BOARD_IDS = {'oled': 'ESP32_2', 'systems': 'ESP32_SYSTEMS'}
DEFAULT_NAMES = {'oled': 'Console Controls', 'systems': 'Ship Systems Touchscreen'}
PAGES = ('overview', 'engineering', 'comms', 'diagnostics')


class Ship:
    def __init__(self):
        self.lock = threading.RLock()
        self.reset()

    def reset(self):
        with self.lock:
            self.values = dict(reactor=75, shields=100, throttle=0,
                               stick_x=0, stick_y=0, stick_twist=0, stick_slider=0,
                               alarm=False, message='SYSTEMS ONLINE', button_presses=0,
                               panel_page='overview', comms_acknowledged=False,
                               last_event='Simulator started', lamp_mode='copilot',
                               copilot=False, copilot_lamp=False, prompt_due=0.0, prompts=0)

    def update(self, change):
        allowed = {'reactor', 'shields', 'throttle', 'alarm', 'message', 'action', 'page', 'lamp_mode',
                   'stick_x', 'stick_y', 'stick_twist', 'stick_slider', 'copilot'}
        if not isinstance(change, dict) or set(change) - allowed:
            raise ValueError('Unknown control')
        with self.lock:
            draft = dict(self.values)
            if 'lamp_mode' in change:
                if change['lamp_mode'] not in ('copilot', 'throttle', 'alarm', 'on', 'off'):
                    raise ValueError('Choose Co-Pilot, Full throttle, Follow alarm, Manual on or Manual off')
                draft['lamp_mode'] = change['lamp_mode']
            for key in ('reactor', 'shields', 'throttle'):
                if key in change:
                    value = float(change[key])
                    if not math.isfinite(value):
                        raise ValueError('Control must be a finite number')
                    draft[key] = round(max(0, min(100, value)))
            for key in ('stick_x', 'stick_y', 'stick_twist', 'stick_slider'):
                if key in change:
                    value = float(change[key])
                    if not math.isfinite(value):
                        raise ValueError('Axis must be a finite number')
                    draft[key] = round(max(0 if key == 'stick_slider' else -100, min(100, value)))
            if 'copilot' in change:
                if not isinstance(change['copilot'], bool):
                    raise ValueError('Co-Pilot seat must be true or false')
                if change['copilot'] != draft['copilot']:
                    draft['copilot'] = change['copilot']
                    draft['copilot_lamp'] = False
                    draft['prompt_due'] = time.monotonic() + random.uniform(3, 7)
            if 'alarm' in change:
                if not isinstance(change['alarm'], bool):
                    raise ValueError('Alarm must be true or false')
                draft['alarm'] = change['alarm']
            if 'message' in change:
                text = str(change['message'])
                draft['message'] = ''.join(c for c in text if 32 <= ord(c) <= 126)[:21]
                draft['comms_acknowledged'] = False
                draft['last_event'] = 'Incoming message updated'
            if 'page' in change:
                if change['page'] not in PAGES:
                    raise ValueError('Unknown touchscreen page')
                draft['panel_page'] = change['page']
            action = change.get('action')
            if action == 'hit':
                draft['shields'] = max(0, draft['shields'] - 20)
                draft['alarm'] = True
                draft['message'] = 'DAMAGE DETECTED'
                draft['comms_acknowledged'] = False
                draft['last_event'] = 'Simulated hit: shields reduced'
            elif action == 'copilot_press':
                if draft['copilot'] and draft['copilot_lamp'] and draft['lamp_mode'] == 'copilot':
                    draft['copilot_lamp'] = False
                    draft['button_presses'] += 1
                    draft['last_event'] = f"Co-Pilot answered ({draft['button_presses']})"
                    draft['prompt_due'] = time.monotonic() + random.uniform(3, 8)
            elif action == 'ack_alarm':
                draft['alarm'] = False
                draft['last_event'] = 'Alarm acknowledged'
            elif action == 'ack_message':
                draft['comms_acknowledged'] = True
                draft['last_event'] = 'Message acknowledged'
            elif action == 'reset':
                self.reset()
                return
            elif action is not None:
                raise ValueError('Unknown action')
            self.values = draft

    def snapshot(self):
        with self.lock:
            if (self.values['copilot'] and self.values['lamp_mode'] == 'copilot'
                    and not self.values['copilot_lamp'] and time.monotonic() >= self.values['prompt_due']):
                self.values['copilot_lamp'] = True
                self.values['prompts'] += 1
                self.values['last_event'] = 'Co-Pilot light is on'
            state = {k: v for k, v in self.values.items() if k != 'prompt_due'}
            return dict(state, speed=state['throttle'] * 9)


def handle_button_message(ship, role, msg):
    """Only a press from the verified OLED controller changes the demo state."""
    if (role == 'oled' and msg.get('v') == 1 and msg.get('type') == 'input'
            and msg.get('board') == 'ESP32_2' and msg.get('id') == BUTTON_ID
            and msg.get('event') == 'press'):
        ship.update(dict(action='copilot_press'))
        return True
    return False


def handle_touch_message(ship, role, msg):
    if not (role == 'systems' and msg.get('v') == 1 and msg.get('type') == 'touch'
            and msg.get('board') == BOARD_IDS['systems']):
        return False
    if msg.get('action') in ('ack_alarm', 'ack_message'):
        ship.update(dict(action=msg['action']))
        return True
    if msg.get('action') == 'page' and msg.get('page') in PAGES:
        ship.update(dict(page=msg['page']))
        return True
    return False


def lamp_output(state):
    mode = state.get('lamp_mode', 'alarm')
    return (mode == 'on' or (mode == 'alarm' and bool(state['alarm']))
            or (mode == 'throttle' and state['throttle'] == 100)
            or (mode == 'copilot' and state['copilot'] and state['copilot_lamp']))


def messages(state):
    lines = [f"THROTTLE {state['throttle']}%", f"SPEED {state['speed']} cm/s"]
    flight_fields = dict(throttle=state['throttle'], speed=state['speed'])
    return {
        'oled': dict(v=1, type='display', id=OLED_ID, lines=lines, alarm=bool(state['alarm']),
                     lamp=dict(id=LAMP_ID, on=lamp_output(state)), **flight_fields),
        'systems': dict(v=1, type='state', id='panel_5_3in_screen_1', state=state),
    }


class LineReader:
    """Bounded JSON newline decoder; discard an oversized line through its newline."""
    def __init__(self):
        self.buffer = bytearray()
        self.dropping = False

    def feed(self, data):
        result = []
        for byte in data:
            if byte == 10:
                if not self.dropping:
                    try:
                        value = json.loads(self.buffer)
                        if isinstance(value, dict):
                            result.append(value)
                    except (ValueError, UnicodeError):
                        pass  # Also ignores ESP32 ROM boot messages.
                self.buffer.clear()
                self.dropping = False
            elif not self.dropping:
                self.buffer.append(byte)
                if len(self.buffer) > 2048:
                    self.buffer.clear()
                    self.dropping = True
        return result


class SerialLink:
    def __init__(self, role, ship):
        self.role, self.ship = role, ship
        self.expected = BOARD_IDS[role]
        self.lock = threading.Lock()
        self.stop = threading.Event()
        self.thread = None
        self.status = dict(port='', status='Not connected', board='', acknowledgments=0,
                           firmware_name='', hardware_id='', firmware='', touch_mode='')
        self.status.update(lamp_supported=False, lamp_report=None)

    def report(self, **updates):
        with self.lock:
            self.status.update(updates)

    def disconnect(self):
        self.stop.set()
        if self.thread:
            self.thread.join(timeout=2)
            if self.thread.is_alive():
                raise ValueError('Previous connection is still closing; try again')
        self.thread = None
        self.report(port='', status='Not connected', board='', lamp_supported=False, lamp_report=None)

    def connect(self, port):
        self.disconnect()
        try:
            import serial
        except ImportError as exc:
            raise ValueError('Install pyserial using the README instructions first') from exc
        self.stop = threading.Event()
        self.report(port=port, status='Opening USB port', board='', acknowledgments=0,
                    lamp_supported=False, lamp_report=None)
        self.thread = threading.Thread(target=self.run, args=(port,), daemon=True)
        self.thread.start()

    def run(self, port):
        try:
            import serial
            with serial.Serial(port, 115200, timeout=0.05, write_timeout=0.5) as device:
                # Some ESP32 boards reset when a serial port opens. Retry hello requests.
                reader, verified, last_seen, next_send = LineReader(), False, 0.0, 0.0
                started = time.monotonic()
                while not self.stop.is_set():
                    now = time.monotonic()
                    for msg in reader.feed(device.read(min(device.in_waiting or 1, 2048))):
                        if msg.get('v') != 1:
                            continue
                        if msg.get('type') == 'hello':
                            if msg.get('board') != self.expected or self.role not in msg.get('caps', []):
                                raise ValueError(f"Expected {self.expected} with {self.role} firmware; received {msg.get('board')}")
                            verified, last_seen = True, now
                            self.report(board=self.expected, status='Firmware connected',
                                        firmware_name=str(msg.get('name', DEFAULT_NAMES[self.role]))[:40],
                                        hardware_id=str(msg.get('uid', ''))[:32],
                                        firmware=str(msg.get('fw', ''))[:40],
                                        touch_mode=str(msg.get('touch', ''))[:32],
                                        lamp_supported='lamp' in msg.get('caps', []))
                        elif verified and msg.get('type') == 'ack':
                            last_seen = now
                            with self.lock:
                                self.status['acknowledgments'] += 1
                                self.status['status'] = 'Receiving display acknowledgments'
                                if self.role == 'oled' and isinstance(msg.get('lamp_on'), bool):
                                    self.status['lamp_report'] = msg['lamp_on']
                        elif verified and msg.get('type') == 'input':
                            if handle_button_message(self.ship, self.role, msg):
                                last_seen = now
                                next_send = 0.0
                        elif verified and msg.get('type') == 'touch':
                            if handle_touch_message(self.ship, self.role, msg):
                                last_seen = now
                                next_send = 0.0
                        elif verified and msg.get('type') == 'error':
                            self.report(status='Board error: ' + str(msg.get('message', 'Unknown')))
                    if verified and now - last_seen > 4:
                        raise ValueError('Firmware stopped responding; reconnect after checking the board')
                    if not verified and now - started > 12:
                        raise ValueError('USB opened, but no matching simulator firmware replied')
                    if now >= next_send:
                        msg = messages(self.ship.snapshot())[self.role] if verified else dict(v=1, type='hello')
                        device.write((json.dumps(msg, separators=(',', ':')) + '\n').encode('ascii'))
                        next_send = now + 0.5
        except Exception as exc:
            self.report(status=str(exc), board='', lamp_supported=False, lamp_report=None)


class Simulator:
    def __init__(self, names_file=None):
        self.ship = Ship()
        self.links = {role: SerialLink(role, self.ship) for role in BOARD_IDS}
        self.connection_lock = threading.Lock()
        self.names_file = Path(names_file) if names_file else None
        self.names = dict(DEFAULT_NAMES)
        if self.names_file and self.names_file.exists():
            try:
                saved = json.loads(self.names_file.read_text())
                for role in self.names:
                    if isinstance(saved.get(role), str) and saved[role].strip():
                        self.names[role] = saved[role].strip()[:40]
            except (OSError, ValueError, AttributeError):
                pass

    def rename(self, role, name):
        if role not in self.links or not isinstance(name, str):
            raise ValueError('Choose a controller and name')
        name = ''.join(c for c in name.strip() if c.isprintable())
        if not 1 <= len(name) <= 40:
            raise ValueError('Use a name between 1 and 40 characters')
        with self.connection_lock:
            updated = dict(self.names, **{role: name})
            if self.names_file:
                temporary = self.names_file.with_suffix('.tmp')
                temporary.write_text(json.dumps(updated, indent=2) + '\n')
                temporary.replace(self.names_file)
            self.names = updated

    def snapshot(self):
        links = {}
        for role, link in self.links.items():
            with link.lock:
                links[role] = dict(link.status)
        try:
            from serial.tools import list_ports
            ports = [dict(device=p.device, description=p.description, serial_number=p.serial_number)
                     for p in list_ports.comports()]
            usb_available = True
        except ImportError:
            ports, usb_available = [], False
        state = self.ship.snapshot()
        return dict(ship=state, links=links, ports=ports, names=dict(self.names),
                    usb_available=usb_available, messages=messages(state),
                    lamp=dict(id=LAMP_ID, mode=state['lamp_mode'], requested_on=lamp_output(state),
                              board_connected=bool(links['oled']['board']),
                              supported=links['oled']['lamp_supported'],
                              reported_on=links['oled']['lamp_report']))


def handler_for(app):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def reply(self, code, content, mime='application/json'):
            data = content.encode() if isinstance(content, str) else json.dumps(content).encode()
            self.send_response(code)
            self.send_header('Content-Type', mime + '; charset=utf-8')
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            if self.path == '/':
                self.reply(200, (ROOT / 'panel.html').read_text(), 'text/html')
            elif self.path == '/api':
                self.reply(200, app.snapshot())
            else:
                self.reply(404, dict(error='Not found'))

        def do_POST(self):
            # Browser requests must come from this local page, not a remote website.
            origin = self.headers.get('Origin')
            if origin and origin != 'http://' + self.headers.get('Host', ''):
                self.reply(403, dict(error='Use the local simulator page'))
                return
            try:
                size = int(self.headers.get('Content-Length', '0'))
                if not 0 < size <= 4096:
                    raise ValueError('Invalid request size')
                body = json.loads(self.rfile.read(size))
                if not isinstance(body, dict):
                    raise ValueError('Expected an object')
                if self.path == '/state':
                    app.ship.update(body)
                elif self.path == '/rename':
                    app.rename(body.get('role'), body.get('name'))
                elif self.path == '/connect':
                    role, port = body.get('role'), body.get('port', '')
                    if role not in app.links or not isinstance(port, str):
                        raise ValueError('Invalid screen or port')
                    with app.connection_lock:
                        if port:
                            available = {p['device'] for p in app.snapshot()['ports']}
                            if port not in available:
                                raise ValueError('Choose a currently available USB serial port')
                            for other_role, link in app.links.items():
                                if other_role != role and link.status['port'] == port:
                                    raise ValueError('Each screen needs its own serial port')
                            app.links[role].connect(port)
                        else:
                            app.links[role].disconnect()
                else:
                    self.reply(404, dict(error='Not found'))
                    return
                self.reply(200, dict(ok=True))
            except (ValueError, TypeError, OSError) as exc:
                self.reply(400, dict(error=str(exc)))
    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    app = Simulator(ROOT / 'controller_names.json')
    server = ThreadingHTTPServer(('127.0.0.1', args.port), handler_for(app))
    print(f'Open http://127.0.0.1:{server.server_port} in your browser. Ctrl+C to stop.', flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        for link in app.links.values():
            link.disconnect()


if __name__ == '__main__':
    main()
