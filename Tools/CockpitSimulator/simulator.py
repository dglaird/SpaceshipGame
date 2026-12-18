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
COCKPIT_PATH = ROOT.parent.parent / 'Content' / 'Cockpit'
CATALOG_PATH = COCKPIT_PATH / 'ShipStates.json'
COCKPIT_CONTROLS = json.loads((COCKPIT_PATH / 'Controls.json').read_text())
OLED_ID = 'panel_5_1in_screen_1'
BUTTON_ID = 'panel_5_16mm_button_1'
LAMP_ID = 'panel_5_22mm_light_1'
BOARD_IDS = {'panel1': 'ESP32_1', 'oled': 'ESP32_2', 'panel3': 'ESP32_3',
             'panel4': 'ESP32_4', 'systems': 'ESP32_SYSTEMS'}
DEFAULT_NAMES = {'panel1': 'Panel 1 and 2.4-inch OLED', 'oled': 'Console Controls',
                 'panel3': 'Panels 4 and 6 Controls', 'panel4': 'Panels 5 and 6 Buttons',
                 'systems': 'Ship Systems Touchscreen'}
BENCH_ACTIONS = {'P5 Button 2': 'ack_alarm', 'P5 Button 3': 'ack_message',
                 'P6 Large Button': 'hit'}
PAGES = ('overview', 'engineering', 'comms', 'diagnostics', 'navigation')
SOLAR_CENTERS = {'Sun': (0, 0, 0), 'Earth': (-26007032, 144786305, -9854),
                 'Saturn': (822906103, 1089018843, -51667819), 'Moon': (-25713022, 145032933, 12347),
                 'Mars': (191291106, -77943291, -6322869), 'Venus': (-12834106, 106815466, 2209138)}



def lamp_frame(dashboard, elapsed):
    result, board_index = {}, {}
    for panel in COCKPIT_CONTROLS['panels']:
        for control in panel['controls']:
            if control['kind'] != 'lamp':
                continue
            board = control['board']
            index = board_index.get(board, 0)
            board_index[board] = index + 1
            effect = control['effect']
            if effect == 'launch_indicator':
                on = dashboard['panel1'][control['index']]
            elif effect == 'launch_lamp':
                on = dashboard['red_lamp']
            elif dashboard['booting']:
                on = (elapsed + index * .11) % .7 < .32
            elif effect == 'relay':
                on = dashboard['relay_lamp']
            else:
                on = not dashboard['dashboard'] and bool(dashboard['stations'] & (1 << control['index']))
            result[control['id']] = on
    return result


class Ship:
    def __init__(self):
        self.lock = threading.RLock()
        self.catalog = json.loads(CATALOG_PATH.read_text())
        self.reset()

    def reset(self):
        with self.lock:
            self.travel = None
            self.switches = {}
            self.default_lamps = {}
            self.radar_gain = 1.0
            self.radar_sliders = None
            self.values = dict(reactor=75, shields=100, throttle=0,
                               stick_x=0, stick_y=0, stick_twist=0, stick_slider=0,
                               alarm=False, message='SYSTEMS ONLINE', button_presses=0,
                               panel_page='overview', comms_acknowledged=False,
                               last_event='Simulator started', lamp_mode='copilot',
                               copilot=False, copilot_lamp=False, prompt_due=0.0, prompts=0)

    def update(self, change):
        allowed = {'reactor', 'shields', 'throttle', 'alarm', 'message', 'action', 'page', 'lamp_mode',
                   'stick_x', 'stick_y', 'stick_twist', 'stick_slider', 'copilot', 'radar_gain'}
        if not isinstance(change, dict) or set(change) - allowed:
            raise ValueError('Unknown control')
        with self.lock:
            draft = dict(self.values)
            gain = self.radar_gain
            if 'radar_gain' in change:
                gain = float(change['radar_gain'])
                if not math.isfinite(gain):
                    raise ValueError('Radar gain must be finite')
                gain = max(0.25, min(1.0, gain))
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
            self.radar_gain = gain

    def set_radar_sliders(self, coarse, fine):
        with self.lock:
            self.radar_sliders = None if coarse is None else (coarse, fine)

    def start_travel(self, copilot):
        if not isinstance(copilot, bool):
            raise ValueError('Co-pilot seat must be true or false')
        with self.lock:
            self.default_lamps.clear()
            self.travel = dict(location='Earth', jump_target='Saturn', jump_state='ready', phase='rockers', entered=time.monotonic(), stations=0,
                               copilot=copilot, message='Initiate Launch Sequence',
                               action='', issue=None, cooldown=0, next_check=0, restored_until=0)

    def travel_input(self, role, control):
        with self.lock:
            t = self.travel
            if not t:
                return False
            now = time.monotonic()
            if role == 'panel1':
                index = int(control)
                if not 0 <= index < 5:
                    raise ValueError('Choose a rocker from 1 to 5')
                key = f'P1 Rocker {index + 1}'
                self.switches[key] = not self.switches.get(key, False)
                if t['phase'] != 'rockers':
                    return True
                t['stations'] |= 1 << index
                if t['stations'] == 31:
                    t.update(phase='boot', entered=now, message='Booting Up')
            elif role == 'panel4' and control == 'launch' and t['phase'] == 'ready':
                settings = self.catalog['game_modes']['main_travel']['scheduler']
                t.update(phase='flight', message='All Systems Normal',
                         next_check=now + settings['grace_seconds_from_flight_enabled'])
            elif role == 'panel4' and control == 'launch' and t['phase'] == 'flight' and t['jump_state'] == 'armed':
                t.update(jump_state='jumping', jump_end=now + 2.4)
            elif role == 'oled' and control == 'relay' and t['issue']:
                issue = t['issue']
                success = issue['resolution']['success']
                t.update(issue=None, message=success['message'], action='',
                         restored_until=now + success['message_seconds'],
                         cooldown=now + issue['activation']['cooldown_seconds'])
            return True

    def control_level(self, key, on, changed):
        with self.lock:
            if key.startswith('P1 Rocker ') and changed and self.travel:
                self.travel_input('panel1', int(key[-1]) - 1)
            self.switches[key] = on

    def control_analog(self, key, value):
        with self.lock:
            if key == 'P4 Rotary':
                self.values['shields'] = round(100 * value / 4095)
            elif key == 'P5 Rotary':
                self.radar_gain = 0.25 + 0.75 * value / 4095

    def control_press(self, key):
        with self.lock:
            if not self.travel:
                return False
            if key == 'P6 Large Button':
                return self.travel_input('panel4', 'launch')
            if self.travel['phase'] != 'flight':
                return True
            def toggle(lamp):
                self.default_lamps[lamp] = not self.default_lamps.get(lamp, False)
            if key.startswith('P2 Button '):
                toggle('P2 Light ' + key[-1])
            elif key.startswith('P6 Button '):
                toggle('P6 Light ' + key[-1])
            elif key == 'P5 Button 1':
                if self.travel['issue']:
                    self.travel_input('oled', 'relay')
                else:
                    on = not self.default_lamps.get('P3 Light 1', False)
                    for lamp in ('P3 Light 1', 'P3 Light 2', 'P3 Light 3',
                                 'P5 Light 1.1', 'P5 Light 1.2', 'P5 Light 2.1', 'P5 Light 2.2'):
                        self.default_lamps[lamp] = on
            elif key in ('P5 Button 2', 'P5 Button 3'):
                toggle(f'P2 Light {random.randint(1, 4)}')
            return True

    def navigation(self, action):
        with self.lock:
            t = self.travel
            if not t or t['phase'] != 'flight' or t['jump_state'] == 'jumping':
                return
            if action == 'next_target':
                bodies = ('Earth', 'Saturn', 'Moon', 'Mars', 'Venus')
                index = bodies.index(t['jump_target'])
                while True:
                    index = (index + 1) % len(bodies)
                    if bodies[index] != t['location']:
                        break
                t.update(jump_target=bodies[index], jump_state='ready')
            elif action == 'select_jump':
                t['jump_state'] = 'armed'
            elif action == 'confirm_jump':
                self.travel_input('panel4', 'launch')

    def travel_snapshot(self):
        t = self.travel
        if not t:
            return None
        now = time.monotonic()
        if t['phase'] == 'boot' and now - t['entered'] >= 2:
            t.update(phase='ready', entered=now, message='Launch')
        if t['phase'] == 'flight':
            issue = t['issue']
            if issue and now >= t['deadline']:
                t.update(issue=None, message='All Systems Normal', action='',
                         cooldown=now + issue['activation']['cooldown_seconds'])
            if now >= t['restored_until'] and not t['issue']:
                t['message'] = 'All Systems Normal'
            settings = self.catalog['game_modes']['main_travel']['scheduler']
            if t['copilot'] and not t['issue'] and now >= max(t['next_check'], t['cooldown'], t['restored_until']):
                t['next_check'] = now + settings['check_interval_seconds']
                if random.random() < settings['chance_per_check']:
                    issue = next((s for s in self.catalog['states'] if s['id'] == 'signal_relay_reset_copilot_2_easy'
                                  and 'main_travel' in s['game_modes']), None)
                    if issue:
                        requirement = issue['crew_requirements']['co_pilot']
                        if requirement['minimum_age_years'] <= 2 and requirement['difficulty_at_minimum_age'] == 'easy':
                            t.update(issue=issue, message=issue['display_message'], action=issue['required_action_text'],
                                     deadline=now + issue['resolution']['timeout']['seconds'])
        if t['jump_state'] == 'jumping' and now >= t['jump_end']:
            location = t['jump_target']
            t.update(location=location, jump_state='ready', jump_target='Saturn' if location == 'Earth' else 'Earth')
        elapsed = now - t['entered']
        if t['phase'] == 'rockers':
            p1 = [i == int(elapsed / .75) % 5 for i in range(5)]
        elif t['phase'] == 'flight':
            p1 = [self.switches.get(f'P1 Rocker {i + 1}', False) for i in range(5)]
        else:
            p1 = [t['phase'] == 'boot' and i == int(elapsed / .25) % 5 for i in range(5)]
        lamp = self.switches.get('P5 Rocker 1', False) if t['phase'] == 'flight' else False
        if t['issue']:
            effect = t['issue']['initial_ship_updates']['effects'][0]
            period = effect['period_seconds']
            lamp = now % period < period * effect['duty_cycle']
        dashboard = dict(v=1, type='dashboard', phase=t['phase'], stations=t['stations'], panel1=p1,
                    dashboard=t['phase'] in ('boot', 'ready', 'flight'), booting=t['phase'] == 'boot',
                    hull=100, shields=self.values['shields'], message=t['message'],
                    action=t['action'], red_lamp=(t['phase'] == 'ready' or t['jump_state'] == 'armed') and now % 1 < .5, relay_lamp=lamp,
                    location=t['location'], jump_target=t['jump_target'], jump_state=t['jump_state'])
        dashboard['lamp_outputs'] = lamp_frame(dashboard, elapsed)
        if t['phase'] == 'flight':
            dashboard['lamp_outputs'].update(self.default_lamps)
            for i in (1, 2):
                dashboard['lamp_outputs'][f'P4 Light {i}'] = self.switches.get('P4 Rocker 1', False)
        return dashboard

    def snapshot(self):
        with self.lock:
            if (not self.travel and self.values['copilot'] and self.values['lamp_mode'] == 'copilot'
                    and not self.values['copilot_lamp'] and time.monotonic() >= self.values['prompt_due']):
                self.values['copilot_lamp'] = True
                self.values['prompts'] += 1
                self.values['last_event'] = 'Co-Pilot light is on'
            state = {k: v for k, v in self.values.items() if k != 'prompt_due'}
            state['radar_gain'] = self.radar_gain
            travel = self.travel_snapshot()
            if self.radar_sliders is not None:
                coarse, fine = self.radar_sliders
                state['radar_range_km'] = (2500, 400000, 1600000000)[coarse * 3 // 4096] * (0.5 + fine / 4095)
            if travel:
                location = travel['location']
                center = SOLAR_CENTERS[location]
                offset = {'Earth': 7971, 'Moon': 6800, 'Saturn': 375000, 'Mars': 6889, 'Venus': 9552}[location]
                position = (center[0] + offset, center[1], center[2])
                target = travel['jump_target']
                state.update(travel=travel, message=travel['message'], location=location, jump_target=target,
                             jump_state=travel['jump_state'], speed_km_s=state['throttle'] * .02,
                             altitude_km=offset - {'Earth': 6371, 'Moon': 1737, 'Saturn': 60268, 'Mars': 3389, 'Venus': 6052}[location],
                             sun_distance_km=math.dist(position, SOLAR_CENTERS['Sun']),
                             jump_distance_km=math.dist(position, SOLAR_CENTERS[target]), x_km=position[0], y_km=position[1], z_km=position[2],
                             radar_contacts=[{'name': name, 'x': pos[0]-position[0], 'y': pos[1]-position[1], 'z': pos[2]-position[2]}
                                             for name, pos in SOLAR_CENTERS.items()])
                state.setdefault('radar_range_km', 400000)
            return dict(state, speed=state['throttle'] * 9)


def handle_button_message(ship, role, msg):
    """Only a press from the verified OLED controller changes the demo state."""
    if (role == 'oled' and msg.get('v') == 1 and msg.get('type') == 'input'
            and msg.get('board') == 'ESP32_2' and msg.get('id') == BUTTON_ID
            and msg.get('event') == 'press'):
        if not ship.travel_input('oled', 'relay'):
            ship.update(dict(action='copilot_press'))
        return True
    return False


def bench_report(role, msg):
    if role == 'systems' or msg.get('board') != BOARD_IDS[role]:
        return None
    return dict(
        screen=msg.get('screen') is True,
        **{
            group: {key: value for key, value in msg.get(group, {}).items()
                    if type(value) is kind and (kind is bool or 0 <= value <= limit)}
            for group, kind, limit in (('inputs', bool, 0), ('outputs', bool, 0),
                                       ('analog', int, 4095), ('presses', int, 2**32 - 1))
            if isinstance(msg.get(group, {}), dict)
        },
    )


def handle_touch_message(ship, role, msg):
    if not (role == 'systems' and msg.get('v') == 1 and msg.get('type') == 'touch'
            and msg.get('board') == BOARD_IDS['systems']):
        return False
    if msg.get('action') in ('next_target', 'select_jump', 'confirm_jump'):
        ship.navigation(msg['action'])
        return True
    if msg.get('action') in ('ack_alarm', 'ack_message'):
        ship.update(dict(action=msg['action']))
        return True
    if msg.get('action') == 'page' and msg.get('page') in PAGES:
        ship.update(dict(page=msg['page']))
        return True
    return False


def lamp_output(state):
    if 'travel' in state:
        return state['travel']['relay_lamp']
    mode = state.get('lamp_mode', 'alarm')
    return (mode == 'on' or (mode == 'alarm' and bool(state['alarm']))
            or (mode == 'throttle' and state['throttle'] == 100)
            or (mode == 'copilot' and state['copilot'] and state['copilot_lamp']))


def messages(state):
    lines = [f"THROTTLE {state['throttle']}%", f"SPEED {state['speed']} cm/s"]
    flight_fields = dict(throttle=state['throttle'], speed=state['speed'])
    result = {
        'oled': dict(v=1, type='display', id=OLED_ID, lines=lines, alarm=bool(state['alarm']),
                     lamp=dict(id=LAMP_ID, on=lamp_output(state)), **flight_fields),
        'systems': dict(v=1, type='state', id='panel_5_3in_screen_1', state=state),
    }
    dashboard = state.get('travel', dict(v=1, type='dashboard', dashboard=False))
    for role in ('panel1', 'panel3', 'panel4'):
        result[role] = dashboard
    if 'travel' in state:
        result['oled'].update(dashboard=dashboard['dashboard'], stations=dashboard['stations'], booting=dashboard['booting'],
                             lamp_outputs=dashboard['lamp_outputs'])
        result['systems']['state'] = {key: value for key, value in state.items() if key != 'travel'}
        result['systems']['state']['dashboard'] = dashboard['dashboard'] or bool(dashboard['stations'] & 2)
    return result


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
        self.status.update(lamp_supported=False, lamp_report=None, bench=None)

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
        if self.role == 'oled':
            self.ship.set_radar_sliders(None, None)
        self.report(port='', status='Not connected', board='', lamp_supported=False, lamp_report=None, bench=None)

    def connect(self, port):
        self.disconnect()
        try:
            import serial
        except ImportError as exc:
            raise ValueError('Install pyserial using the README instructions first') from exc
        self.stop = threading.Event()
        self.report(port=port, status='Opening USB port', board='', acknowledgments=0,
                    lamp_supported=False, lamp_report=None, bench=None)
        self.thread = threading.Thread(target=self.run, args=(port,), daemon=True)
        self.thread.start()

    def run(self, port):
        try:
            import serial
            with serial.Serial(port, 115200, timeout=0.05, write_timeout=0.5) as device:
                # Some ESP32 boards reset when a serial port opens. Retry hello requests.
                prior_inputs = {}
                prior_presses = {}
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
                        elif verified and msg.get('board', self.expected) != self.expected:
                            continue
                        elif verified and msg.get('type') == 'bench':
                            bench = bench_report(self.role, msg)
                            if bench is not None:
                                last_seen = now
                                self.report(bench=bench, status='Receiving live panel data')
                                analog = bench.get('analog', {})
                                if self.role == 'oled' and 'P5 Slider 1' in analog and 'P5 Slider 2' in analog:
                                    self.ship.set_radar_sliders(analog['P5 Slider 1'], analog['P5 Slider 2'])
                                for key, value in analog.items():
                                    self.ship.control_analog(key, value)
                                for key, value in bench.get('inputs', {}).items():
                                    changed = key in prior_inputs and value != prior_inputs[key]
                                    if key not in prior_inputs or changed:
                                        self.ship.control_level(key, value, changed)
                                    prior_inputs[key] = value
                                for key, count in bench.get('presses', {}).items():
                                    prior = prior_presses.get(key, count)
                                    if 'Button' in key and 0 < count - prior <= 32:
                                        for _ in range(count - prior):
                                            self.ship.control_press(key)
                                    prior_presses[key] = count
                        elif verified and self.role == 'panel4' and msg.get('type') == 'bench_press':
                            control = msg.get('control')
                            if not self.ship.travel and isinstance(control, str) and control in BENCH_ACTIONS:
                                if control != 'P6 Large Button' or not self.ship.travel_input('panel4', 'launch'):
                                    self.ship.update(dict(action=BENCH_ACTIONS[control]))
                                last_seen = now
                                next_send = 0.0
                        elif verified and msg.get('type') == 'ack':
                            last_seen = now
                            with self.lock:
                                self.status['acknowledgments'] += 1
                                self.status['status'] = 'Receiving display acknowledgments'
                                if self.role == 'oled' and isinstance(msg.get('lamp_on'), bool):
                                    self.status['lamp_report'] = msg['lamp_on']
                        elif verified and msg.get('type') == 'input':
                            if not self.ship.travel and handle_button_message(self.ship, self.role, msg):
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
                        msg = messages(self.ship.snapshot()).get(self.role) if verified else dict(v=1, type='hello')
                        if msg is not None:
                            device.write((json.dumps(msg, separators=(',', ':')) + '\n').encode('ascii'))
                        next_send = now + 0.5
        except Exception as exc:
            self.report(status=str(exc), board='', lamp_supported=False, lamp_report=None, bench=None)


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
                elif self.path == '/travel':
                    action = body.get('action')
                    if action == 'start':
                        app.ship.start_travel(body.get('copilot', True))
                    elif action == 'rocker':
                        app.ship.travel_input('panel1', body.get('index'))
                    elif action == 'launch':
                        app.ship.travel_input('panel4', 'launch')
                    elif action == 'relay':
                        app.ship.control_press('P5 Button 1')
                    elif action == 'control':
                        key = body.get('id')
                        if not isinstance(key, str) or not any(c['id'] == key and c['kind'] in ('button', 'rocker') for p in COCKPIT_CONTROLS['panels'] for c in p['controls']):
                            raise ValueError('Unknown cockpit control')
                        if 'Rocker' in key:
                            app.ship.control_level(key, not app.ship.switches.get(key, False), True)
                        else:
                            app.ship.control_press(key)
                    elif action in ('next_target', 'select_jump', 'confirm_jump'):
                        app.ship.navigation(action)
                    else:
                        raise ValueError('Unknown Main Travel action')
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
