import json
import threading
import unittest
from unittest.mock import patch
import tempfile
from pathlib import Path
from http.server import ThreadingHTTPServer
from urllib.request import Request, urlopen
from urllib.error import HTTPError
from simulator import (Ship, LineReader, Simulator, handler_for, messages, lamp_output,
                       handle_button_message, handle_touch_message)


class SimulatorTests(unittest.TestCase):
    def test_lamp_manual_modes_alarm_mode_and_invalid_input(self):
        ship = Ship()
        self.assertFalse(lamp_output(ship.snapshot()))
        ship.update(dict(lamp_mode='on'))
        self.assertTrue(messages(ship.snapshot())['oled']['lamp']['on'])
        self.assertEqual(messages(ship.snapshot())['oled']['lamp']['id'], 'panel_5_22mm_light_1')
        ship.update(dict(action='hit', lamp_mode='off'))
        self.assertTrue(ship.snapshot()['alarm'])
        self.assertFalse(lamp_output(ship.snapshot()))
        ship.update(dict(lamp_mode='alarm'))
        self.assertTrue(lamp_output(ship.snapshot()))
        ship.update(dict(action='ack_alarm'))
        self.assertFalse(lamp_output(ship.snapshot()))
        before = ship.snapshot()
        with self.assertRaises(ValueError):
            ship.update(dict(lamp_mode='invalid'))
        self.assertEqual(ship.snapshot(), before)
        ship.update(dict(lamp_mode='on'))
        ship.update(dict(action='reset'))
        self.assertEqual(ship.snapshot()['lamp_mode'], 'copilot')
        self.assertFalse(lamp_output(ship.snapshot()))
        output = Simulator().snapshot()['lamp']
        self.assertFalse(output['board_connected'])
        self.assertIsNone(output['reported_on'])

    def test_physical_button_updates_multiple_fields_and_screen_packet(self):
        ship = Ship()
        packet = dict(v=1, type='input', board='ESP32_2',
                      id='panel_5_16mm_button_1', event='press')
        # Feed the exact Arduino message as fragmented USB bytes.
        reader = LineReader()
        wire = (json.dumps(packet) + '\n').encode()
        self.assertEqual(reader.feed(wire[:20]), [])
        decoded = reader.feed(wire[20:])[0]
        ship.update(dict(throttle=100, stick_x=-60, stick_slider=100))
        self.assertFalse(messages(ship.snapshot())['oled']['lamp']['on'])
        with patch('simulator.time.monotonic', return_value=10):
            ship.update(dict(copilot=True))
            self.assertFalse(lamp_output(ship.snapshot()))
            self.assertTrue(handle_button_message(ship, 'oled', decoded))
            self.assertEqual(ship.snapshot()['button_presses'], 0)
        with patch('simulator.time.monotonic', return_value=20):
            self.assertTrue(lamp_output(ship.snapshot()))
            self.assertTrue(handle_button_message(ship, 'oled', decoded))
            state = ship.snapshot()
            self.assertEqual(state['last_event'], 'Co-Pilot answered (1)')
            self.assertFalse(lamp_output(state))
        oled = messages(state)['oled']
        self.assertEqual(oled['lines'], ['THROTTLE 100%', 'SPEED 900 cm/s'])
        self.assertEqual(messages(state)['systems']['state']['stick_x'], -60)
        for invalid, role in [(dict(packet, event='release'), 'oled'),
                              (dict(packet, id='wrong'), 'oled'),
                              (dict(packet, board='ESP32_RADAR'), 'oled'),
                              (packet, 'systems')]:
            self.assertFalse(handle_button_message(ship, role, invalid))
        with patch('simulator.time.monotonic', return_value=20):
            self.assertEqual(ship.snapshot(), state)

    def test_chase_default_lamps_and_red_button_jump(self):
        ship = Ship()
        with patch('simulator.time.monotonic', return_value=100):
            ship.start_travel(False)
        for step in range(10):
            with patch('simulator.time.monotonic', return_value=100 + step * .75):
                frame = ship.snapshot()['travel']
                self.assertEqual(frame['panel1'], [i == step % 5 for i in range(5)])
        with patch('simulator.time.monotonic', return_value=108):
            for index in range(5):
                ship.travel_input('panel1', index)
        with patch('simulator.time.monotonic', return_value=111):
            ship.snapshot()
            ship.control_press('P6 Large Button')
            ship.control_press('P2 Button 1_2')
            self.assertTrue(ship.snapshot()['travel']['lamp_outputs']['P2 Light 2'])
            ship.control_press('P2 Button 2_2')
            self.assertFalse(ship.snapshot()['travel']['lamp_outputs']['P2 Light 2'])
            ship.control_level('P1 Rocker 1', False, True)
            self.assertFalse(ship.snapshot()['travel']['lamp_outputs']['P1 Light 1'])
            ship.navigation('next_target')
            ship.navigation('next_target')
            self.assertEqual(ship.snapshot()['travel']['jump_target'], 'Mars')
            ship.navigation('select_jump')
            ship.control_press('P6 Large Button')
            self.assertEqual(ship.snapshot()['travel']['jump_state'], 'jumping')
        with patch('simulator.time.monotonic', return_value=114):
            self.assertEqual(ship.snapshot()['travel']['location'], 'Mars')

    def test_state_and_validation(self):
        ship = Ship()
        ship.update(dict(reactor=120, throttle=-1))
        self.assertEqual(ship.snapshot()['reactor'], 100)
        self.assertEqual(ship.snapshot()['throttle'], 0)
        before = ship.snapshot()
        with self.assertRaises(ValueError):
            ship.update(dict(reactor=50, shields=float('nan')))
        self.assertEqual(before, ship.snapshot())
        with self.assertRaises(ValueError):
            ship.update(dict(alarm='false'))
        ship.update(dict(action='hit'))
        self.assertEqual(ship.snapshot()['shields'], 80)
        self.assertTrue(ship.snapshot()['alarm'])
        ship.update(dict(action='reset'))
        self.assertEqual(ship.snapshot()['shields'], 100)

    def test_matching_screen_ids_and_ascii_limits(self):
        ship = Ship()
        ship.update(dict(message='hello\n' + '\u2603' + 'x' * 50))
        packets = messages(ship.snapshot())
        self.assertEqual(packets['oled']['id'], 'panel_5_1in_screen_1')
        self.assertEqual(packets['systems']['id'], 'panel_5_3in_screen_1')
        self.assertEqual(len(packets['oled']['lines']), 2)
        self.assertTrue(all(len(line) <= 21 for line in packets['oled']['lines']))
        json.dumps(packets).encode('ascii')

    def test_touch_events_update_both_screens_and_ignore_wrong_controller(self):
        ship = Ship()
        ship.update(dict(action='hit'))
        self.assertTrue(messages(ship.snapshot())['oled']['alarm'])
        event = dict(v=1, type='touch', board='ESP32_SYSTEMS', action='ack_alarm')
        wire = (json.dumps(event) + '\n').encode()
        decoded = LineReader().feed(wire)[0]
        self.assertTrue(handle_touch_message(ship, 'systems', decoded))
        self.assertFalse(ship.snapshot()['alarm'])
        self.assertFalse(messages(ship.snapshot())['oled']['alarm'])
        self.assertFalse(messages(ship.snapshot())['systems']['state']['alarm'])
        self.assertFalse(handle_touch_message(ship, 'oled', decoded))
        self.assertTrue(handle_touch_message(ship, 'systems', dict(event, action='page', page='comms')))
        self.assertEqual(ship.snapshot()['panel_page'], 'comms')
        self.assertFalse(handle_touch_message(ship, 'systems', dict(event, action='page', page='invalid')))
        self.assertTrue(handle_touch_message(ship, 'systems', dict(event, action='ack_message')))
        self.assertTrue(ship.snapshot()['comms_acknowledged'])
        ship.update(dict(message='New incoming message'))
        self.assertFalse(ship.snapshot()['comms_acknowledged'])

    def test_controller_names_persist_without_changing_role(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'names.json'
            app = Simulator(path)
            app.rename('systems', 'Engineering Screen')
            restored = Simulator(path)
            self.assertEqual(restored.names['systems'], 'Engineering Screen')
            self.assertEqual(restored.links['systems'].expected, 'ESP32_SYSTEMS')
            with self.assertRaises(ValueError):
                app.rename('systems', '')
            self.assertEqual(json.loads(path.read_text())['systems'], 'Engineering Screen')

    def test_fragmented_and_oversize_serial_frames(self):
        reader = LineReader()
        self.assertEqual(reader.feed(b'{"v":'), [])
        self.assertEqual(reader.feed(b'1}\nboot message\n'), [dict(v=1)])
        self.assertEqual(reader.feed(b'x' * 3000 + b'{"bad":1}\n{"ok":1}\n'), [dict(ok=1)])

    def test_local_http_updates_and_bad_requests(self):
        app = Simulator()
        server = ThreadingHTTPServer(('127.0.0.1', 0), handler_for(app))
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        base = f'http://127.0.0.1:{server.server_port}'
        try:
            with urlopen(base) as response:
                self.assertIn('Spaceship cockpit simulator', response.read().decode())
            req = Request(base + '/state', data=b'{"action":"hit"}', headers={'Content-Type': 'application/json'})
            with urlopen(req) as response:
                self.assertTrue(json.load(response)['ok'])
            with urlopen(base + '/api') as response:
                self.assertEqual(json.load(response)['ship']['shields'], 80)
            req = Request(base + '/state', data=b'{"action":"ack_alarm"}')
            with urlopen(req) as response:
                self.assertTrue(json.load(response)['ok'])
            req = Request(base + '/state', data=b'{"page":"diagnostics"}')
            with urlopen(req) as response:
                self.assertTrue(json.load(response)['ok'])
            req = Request(base + '/state', data=b'{"lamp_mode":"on"}')
            with urlopen(req) as response:
                self.assertTrue(json.load(response)['ok'])
            req = Request(base + '/rename', data=b'{"role":"systems","name":"Test Screen"}')
            with urlopen(req) as response:
                self.assertTrue(json.load(response)['ok'])
            with urlopen(base + '/api') as response:
                snapshot = json.load(response)
                self.assertFalse(snapshot['ship']['alarm'])
                self.assertEqual(snapshot['ship']['panel_page'], 'diagnostics')
                self.assertEqual(snapshot['names']['systems'], 'Test Screen')
                self.assertTrue(snapshot['lamp']['requested_on'])
                self.assertTrue(snapshot['messages']['oled']['lamp']['on'])
            req = Request(base + '/state', data=b'[]')
            with self.assertRaises(HTTPError) as failure:
                urlopen(req)
            self.assertEqual(failure.exception.code, 400)
            req = Request(base + '/state', data=b'{}', headers={'Origin': 'https://example.com'})
            with self.assertRaises(HTTPError) as failure:
                urlopen(req)
            self.assertEqual(failure.exception.code, 403)
        finally:
            server.shutdown(); server.server_close(); thread.join()


if __name__ == '__main__':
    unittest.main()
