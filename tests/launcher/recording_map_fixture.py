#!/usr/bin/env python3
"""Writes the made-up match behind the shared cases of the map from above (core_parity.sh).

    recording_map_fixture.py [--check]

Three files in fixtures/recordings, in the shape in which the programs demofacts and mapplan answer: made-up-map.json
(the list), made-up-map.places.json (--places) and made-up-map.plan.json (the ground). Everything in them is
invented: no place of a game's map, no player. A deathmatch, then a match with rounds, in which players are lost and
seen again, die, change sides, come late and leave, throw a grenade and plant a bomb.
"""
import base64
import json
import sys
from pathlib import Path

FOLDER = Path(__file__).resolve().parent / 'fixtures/recordings'


def number(value):
    value = ~(value << 1) if value < 0 else value << 1
    out = bytearray()
    while value > 127:
        out.append(value & 127 | 128)
        value >>= 7
    return bytes(out + bytes([value]))


def track(start, places):
    out, before = bytearray(), (start, 0, 0, 0)
    for place in places:
        for new, old in zip(place[:4], before):
            out += number(new - old)
        out.append(place[4] & 255)
        before = place
    return base64.b64encode(out).decode()


def walk(start, end, at, step, look=0, turn=0, every=250):
    """From `at`, by `step` each time."""
    return [(time, *(a + b * i for a, b in zip(at, step)), look + turn * i) for i, time in enumerate(range(start, end, every))]


def runs(cells):
    out = bytearray()
    for value in cells:
        if out and out[-1] == value and out[-2] < 255:
            out[-2] += 1
        else:
            out += bytes([0, value])
    return base64.b64encode(out).decode()


def kill(time, victim, victim_team, attacker, attacker_team, places, number_=None, way=None):
    listed = {'time': time, 'round': number_, 'victim': victim, 'victimTeam': victim_team, 'attacker': attacker, 'attackerTeam': attacker_team,
              'weapon': None if way else 3, 'weaponName': None if way else 'thompson_mp', 'way': way, 'withBomb': False, 'fromKillCam': False, 'teamKill': False}
    return listed, {'victim': places[0], 'attacker': places[1]}


def round_(number_, start, end, until, winner, how, allies, axis, played):
    return {'number': number_, 'start': start, 'end': end, 'until': until, 'startSeen': True, 'winner': winner, 'how': how, 'allies': allies, 'axis': axis, 'played': played}


def main():
    free = [kill(6000, 1, 'none', 0, 'none', ([210, -90, 8], [100, 40, 0])), kill(11000, 0, 'none', 2, 'none', ([340, 40, 0], None)),
            kill(16000, 2, 'none', 2, 'none', (None, None), way='suicide')]
    rounds = [kill(29000, 2, 'axis', 0, 'allies', ([900, 460, 64], [-200, 300, -16]), 1), kill(32000, 1, 'allies', 2, 'axis', ([-610, 40, 0], None), 1),
              kill(35000, 0, 'allies', 3, 'axis', ([-20, 300, -16], None), 1), kill(50000, 1, 'allies', 1, 'allies', ([-300, 0, 0], [-300, 0, 0]), 2, 'suicide'),
              kill(55000, 2, 'axis', None, None, (None, None), 2, 'fell'), kill(56000, 4, 'axis', 0, 'allies', ([64, 64, 0], [128, 200, 0]), 2)]
    names = ['^2Ann', 'Ben\u202e', 'Cas', 'Dee', '^1^2']
    facts = {
        'format': 1, 'readable': True, 'stopped': 'cut', 'stopOffset': 999, 'edition': 'original', 'version': '1.3', 'protocol': 118, 'length': 80000, 'lostCommands': 0,
        'players': [{'id': i, 'name': name, 'team': team} for i, (name, team) in enumerate(zip(names, ['allies', 'allies', 'axis', 'axis', 'axis']))],
        'parts': [
            {'map': 'mp_old_mill', 'mode': 'dm', 'server': 'Orchard', 'start': 0, 'end': 20000, 'serverTime': 1000, 'offset': 0, 'restarts': 0, 'recorder': 0, 'rounds': [],
             'kills': [listed for listed, _ in free], 'bomb': [], 'killCams': [[11500, 13000]], 'fired': [], 'scoreboard': None},
            {'map': 'mp_second_mill', 'mode': 'sd', 'server': 'Orchard', 'start': 20000, 'end': 80000, 'serverTime': 900, 'offset': 500, 'restarts': 3, 'recorder': 0,
             'rounds': [round_(1, 22000, 40000, 42000, 'axis', 'eliminated', 0, 1, [0, 1, 2, 3]), round_(2, 42000, 60000, 62000, 'allies', 'defused', 1, 1, [0, 1, 2, 3, 4]),
                        round_(3, 64000, None, 80000, None, None, None, None, [])],
             'kills': [listed for listed, _ in rounds], 'bomb': [{'time': 48000, 'what': 'planted', 'round': 2}], 'killCams': [[35500, 38000]], 'fired': [], 'scoreboard': None}]}
    first = {
        'start': 0,
        'tracks': [{'player': 0, 'team': 'none', 'places': track(0, walk(0, 11000, (-100, 40, 0), (10, 0, 0), 250, 3) + walk(14000, 20000, (2000, 2000, 80), (-7, 13, -1), 10, -9))},
                   # sent only now and then, one place alone, and a leap that is no walk
                   {'player': 1, 'team': 'none', 'places': track(0, walk(500, 2000, (300, -100, 8), (-9, 1, 0)) + [(3100, 260, -95, 8, 200), (3400, 1900, -95, 8, 10)]
                                                                 + walk(5000, 6000, (222, -94, 8), (-3, 1, 0), 4, -6) + walk(9000, 12000, (-900, 700, 40), (0, -25, 0), 192))}],
        'stays': [{'player': 0, 'team': 'none', 'start': 0, 'end': 20000}, {'player': 1, 'team': 'none', 'start': 500, 'end': 18000}, {'player': 2, 'team': 'none', 'start': 750, 'end': 20000}],
        'flights': [track(0, [(2000, 0, 0, 60, 0), (2100, 100, 5, 90, 0), (2200, 200, 10, 112, 0), (2300, 300, 15, 126, 0), (3300, 320, 16, 0, 0), (4300, 320, 16, 0, 0)])],
        'kills': [places for _, places in free], 'objectives': [], 'planted': [], 'killCams': [[11500, 13000]]}
    second = {
        'start': 20000,
        'tracks': [{'player': 0, 'team': 'allies', 'places': track(20000, walk(20000, 21900, (0, 0, 0), (1, 1, 0)) + walk(22000, 35000, (-1060, 300, -16), (20, 0, 0), 128, 1)
                                                                   + walk(42000, 64000, (-700, 200, 0), (12, 0, 0), 0, 7) + walk(64000, 80000, (500, -500, 0), (-9, 9, 1), 96))},
                   {'player': 1, 'team': 'allies', 'places': track(20000, walk(22000, 32000, (-1010, 40, 0), (10, 0, 0), 60) + walk(42000, 50000, (-620, 0, 0), (10, 0, 0), 0)
                                                                   + walk(64000, 80000, (-500, -500, 200), (4, 4, -3), 30, 2))},
                   {'player': 2, 'team': 'axis', 'places': track(20000, walk(26000, 29000, (1200, 700, 64), (-25, -20, 0), 140) + walk(45000, 46000, (800, 0, 0), (-10, 0, 0), 128)
                                                                 + walk(52000, 54800, (600, 100, 0), (-10, 5, 0), 120))},
                   {'player': 4, 'team': 'allies', 'places': track(20000, walk(44000, 48000, (0, -300, 0), (8, 8, 0), 32))},
                   {'player': 4, 'team': 'axis', 'places': track(20000, walk(52000, 56000, (320, 320, 0), (-16, -16, 0), 160))}],
        'stays': [{'player': 0, 'team': 'allies', 'start': 20000, 'end': 80000}, {'player': 1, 'team': 'allies', 'start': 20000, 'end': 80000},
                  {'player': 2, 'team': 'axis', 'start': 20000, 'end': 80000}, {'player': 3, 'team': 'axis', 'start': 20000, 'end': 70000},
                  {'player': 4, 'team': 'allies', 'start': 43000, 'end': 50000}, {'player': 4, 'team': 'axis', 'start': 50000, 'end': 80000}],
        'flights': [track(20000, [(45000, -550, 200, 60, 0), (45100, -440, 200, 95, 0), (45200, -330, 200, 120, 0)])],
        'kills': [places for _, places in rounds],
        'objectives': [{'start': 22000, 'end': 48000, 'what': 'siteA', 'at': [800, 0, 0]}, {'start': 22000, 'end': 48000, 'what': 'siteB', 'at': [-800, -31, 0]},
                       {'start': 48000, 'end': 60000, 'what': 'bomb', 'at': [790, 5, 0]}, {'start': 64000, 'end': 80000, 'what': 'siteA', 'at': [800, 0, 0]},
                       {'start': 64000, 'end': 70000, 'what': 'mark', 'at': [0, 0, 100]}],
        'planted': [48000], 'killCams': [[35500, 38000]]}
    places = {'format': 1, 'readable': True, 'stopped': 'cut', 'length': 80000, 'parts': [first, second]}
    # 24 by 12 cells of 64 units: a yard of earth and grass that rises to the east, a house with a floor above it, a pond.
    width, height = 24, 12
    ground, upstairs = [], []
    for row in range(height):
        for column in range(width):
            edge = row in (0, height - 1) or column in (0, width - 1)
            house = 14 <= column <= 20 and 3 <= row <= 8
            wall = house and (column in (14, 20) or row in (3, 8)) and (column, row) != (14, 5)
            kind = 2 if house else 7 if 3 <= column <= 5 and 7 <= row <= 9 else 1 if row < 5 else 0
            level = 4 if house else min(30, column + row // 4)
            ground.append(0 if edge else 1 if wall else 2 + kind * 31 + level)
            upstairs.append(2 + 2 * 31 + 24 if 15 <= column <= 17 and 4 <= row <= 7 else 0)
    plan = {'format': 1, 'stop': None, 'left': -768, 'top': 384, 'unit': 64, 'width': width, 'height': height, 'low': -20, 'high': 130, 'levels': 31,
            'kinds': ['earth', 'grass', 'wood', 'stone', 'sand', 'snow', 'metal', 'water'], 'ground': runs(ground), 'upstairs': runs(upstairs)}
    same = True
    for name, value in [('made-up-map.json', facts), ('made-up-map.places.json', places), ('made-up-map.plan.json', plan)]:
        text = json.dumps(value, ensure_ascii=False, separators=(',', ':')) + '\n'
        file = FOLDER / name
        if '--check' not in sys.argv:
            file.write_text(text, encoding='utf-8')
        elif not file.exists() or file.read_text(encoding='utf-8') != text:
            print(f'{file.name} is not what this script writes', file=sys.stderr)
            same = False
    return 0 if same else 1


if __name__ == '__main__':
    raise SystemExit(main())
