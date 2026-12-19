"""Drive the config bridge as the settings page would, so each new option can be screenshotted."""
import json
import subprocess
import sys
import time
import websocket

UUID = 'e332384a-82fc-48d3-9409-016d9adc2d1c'
PORT = int(sys.argv[1])
URL = 'ws://localhost:%d/config/%s/bridge' % (PORT, UUID)

CASES = [
    ('solar', {'theme_mode': 2, 'hand_mode': 5, 'slots': [1, 2, 3]}),
    ('two_slots', {'theme_mode': 0, 'slots': [1, 0, 3]}),
    ('one_slot', {'theme_mode': 0, 'slots': [0, 3, 0]}),
    ('no_slots_no_hand', {'theme_mode': 0, 'slots': [0, 0, 0], 'hand_mode': 0}),
]

ws = websocket.create_connection(URL, timeout=15)
next_id = [1]


def wait(kind=None, target=None, limit=25):
    for _ in range(limit):
        msg = json.loads(ws.recv())
        if kind and msg.get('kind') != kind:
            continue
        if target and msg.get('target') != target:
            continue
        return msg
    raise RuntimeError('timeout')


def call(method, message, target='pkjs'):
    cid = next_id[0]
    next_id[0] += 1
    ws.send(json.dumps({'id': cid, 'method': method, 'target': target, 'message': message}))
    return json.loads(wait('reply')['json'])


wait('ready', 'pkjs')
print('getState ->', call('sendMessage', {'type': 'getState'}))

for name, config in CASES:
    reply = call('sendMessage', {'type': 'set', 'config': config})
    print('%-18s set -> %s' % (name, reply))
    time.sleep(3)
    subprocess.run(['pebble', 'screenshot', '--emulator', 'gabbro', '--vnc', '--scale', '2',
                    '--no-open', 'v_%s.png' % name], cwd='/home/famichu/pebble/arc-face',
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ws.close()
