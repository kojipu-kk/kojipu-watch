"""The faces in the store screenshots: each a different layout, set of complications and colours.

Public cities only, no badge, no personal text. store-assets.py sets steps, distance, calories and
active time on the emulator; it has no heart rate in time, so no face shows it. Every face fills 8 slots: 7 rows with the large
clock (one row on 2 slots), or 8 with the small one (at most 7 rows of small items); at most 4 compact place weathers and 6 compact times,
and two compact items per row (three crowd each other out). Loaded by store-assets.py and imported into
the emulator one by one. A face is the stored rows format (settings.js toRows); fields left out
take their defaults.
"""

CITIES = {
    'LON': ('Europe/London', 'London', 51.5072, -0.1276),
    'NYC': ('America/New_York', 'New York', 40.7128, -74.0060),
    'TYO': ('Asia/Tokyo', 'Tokyo', 35.6762, 139.6503),
    'SYD': ('Australia/Sydney', 'Sydney', -33.8688, 151.2093),
    'PAR': ('Europe/Paris', 'Paris', 48.8566, 2.3522),
    'DXB': ('Asia/Dubai', 'Dubai', 25.2048, 55.2708),
    'SFO': ('America/Los_Angeles', 'San Francisco', 37.7749, -122.4194),
    'RIO': ('America/Sao_Paulo', 'Rio de Janeiro', -22.9068, -43.1729),
    'BKK': ('Asia/Bangkok', 'Bangkok', 13.7563, 100.5018),
    'REK': ('Atlantic/Reykjavik', 'Reykjavik', 64.1466, -21.9426),
    'MEX': ('America/Mexico_City', 'Mexico City', 19.4326, -99.1332),
    'CPT': ('Africa/Johannesburg', 'Cape Town', -33.9249, 18.4241),
    'CAI': ('Africa/Cairo', 'Cairo', 30.0444, 31.2357),
}


def place(code):
    tz, name, lat, lon = CITIES[code]
    return {'code': code, 'tz': tz, 'city': {'name': name, 'lat': lat, 'lon': lon}}


def time_row(code, icon='daynight'):        # a full-width time row with its weather
    return {'items': [dict(place(code), type='time', weather=True, icon=icon)]}


def place_row(code):                         # full-width place weather
    return {'items': [dict(place(code), type='placeWeather')]}


def compact_times(*codes):                   # 2 or 3 compact times in one row
    return {'items': [dict(place(c), type='time') for c in codes]}


def compact_places(*codes):                  # 2 or 3 compact place weathers
    return {'items': [dict(place(c), type='placeWeather') for c in codes]}


def clock(code, size='large'):
    """The Main Clock fixed to a city: each face shows another time and date, and the
    weather icons stay true (the clock is never staged). None: local time, for a face with
    the next meeting (meetings show in the phone's time, so a fixed clock would not match)."""
    if code is None:
        return {'items': [{'type': 'clock', 'size': size, 'mode': 'local', 'home': None, 'fixed': None}]}
    return {'items': [{'type': 'clock', 'size': size, 'mode': 'fixed', 'home': None, 'fixed': place(code)}]}


def row(*items):
    return {'items': list(items)}


def custom(bg, text, accent):
    return {'bg': 'custom', 'custom': {'bg': bg, 'text': text, 'accent': accent}, 'mode': 'fixed', 'allAccent': False}


def named(bg, accent, mode='fixed', all_accent=False):
    return {'bg': bg, 'accent': accent, 'mode': mode, 'allAccent': all_accent}


def everyday(watch_tz=None):
    """The everyday use, first and on the banner: rain here, thunder in London, a moon in Sydney
    (the store build makes that weather up, dev.h TT_DEV_STATE 7), the next meeting, in black and red."""
    return {
        'colors': named('black', 'red'),
        'rows': [row('day', 'badge', 'date'), clock(None), {'items': [{'type': 'weatherHere'}]},
                 time_row('LON', 'weather'), time_row('SYD', 'weather'),
                 {'items': [{'type': 'meeting'}]}, row('steps', 'status', 'battery')],
    }


# The Glance GIF's faces: the shortest Glance, so every text scrolls once and rests again.
SHORT_GLANCE = {'on': True, 'minutes': 0.25, 'scroll': True, 'battery': True, 'heartRate': True, 'buzz': True}


def widgets():
    """The Glance GIF's second face: what the Everyday face does not show (the rain warning, the heart
    rate and the notification are made up, dev.h TT_DEV_STATE 8)."""
    return {
        'colors': named('black', 'red'), 'clockItem': 'battery',
        'rows': [row('dayLong', 'week'), clock(None, 'small'), {'items': [{'type': 'weatherHere'}]},
                 row('heartRate', 'stepsGoal'), compact_times('NYC', 'PAR'), place_row('DXB'),
                 {'items': [{'type': 'notifications'}]}, row('sun', 'countdown')],
        'countdown': {'label': 'NYE', 'at': '2027-01-01T00:00'},
    }


FACES = [
    ('Everyday', None),   # everyday() below
    ('Matrix', {
        'colors': custom('#000000', '#00FF00', '#AAFFAA'),
        'seconds': 'always', 'colonAccent': True,
        'rows': [row('dayLong', 'date'), clock('BKK'), compact_times('TYO', 'SFO'), compact_times('LON', 'RIO'),
                 row('steps', 'distance', 'calories'), row('sun', 'hiLo'), row('week', 'battery')],
    }),
    ('Ember', {
        'colors': custom('#550000', '#FFAA55', '#FFFF00'),
        'rows': [row('fullDate'), clock('SFO'), {'items': [{'type': 'weatherHere'}]}, time_row('DXB', 'weather'),
                 time_row('BKK', 'weather'), time_row('CAI', 'weather'), row('countdown', 'hiLo')],
        'countdown': {'label': 'NYE', 'at': '2027-01-01T00:00'},
    }),
    ('Amber terminal', {
        'colors': custom('#000000', '#FFAA00', '#FFFF55'),
        'units': {'clock': '24', 'temp': 'C', 'date': 'DM'},
        'rows': [row('dayLong', 'week'), clock('PAR', 'small'), time_row('LON'), time_row('NYC'), time_row('TYO'),
                 time_row('SYD'), row('sun', 'hiLo'), row('steps', 'battery')],
    }),
    ('Racing red', {
        'colors': custom('#AA0000', '#FFFFFF', '#FFFF00'),
        'units': {'clock': '12', 'temp': 'F', 'date': 'MD'}, 'timeAlign': 'center', 'seconds': 'off',
        'rows': [row('dayLong', 'monthLong', 'dayNum'), clock('NYC'), compact_places('MEX', 'RIO'),
                 time_row('SFO'), time_row('LON'), row('weatherIcon', 'temperature', 'hiLo'), row('steps', 'battery')],
    }),
    ('Sunset', {
        'colors': custom('#550055', '#FFAAFF', '#FFAA00'),
        'rows': [clock('LON'), row('day', 'date'), compact_places('REK', 'DXB'), compact_times('BKK', 'SYD'),
                 time_row('CPT', 'weather'), time_row('RIO', 'weather'), row('sun', 'aqi')],
    }),
    ('Ocean', {
        'colors': named('royal', 'orange'),
        'rows': [clock('CAI'), row('day', 'date'), time_row('PAR'), time_row('NYC'), place_row('SYD'),
                 {'items': [{'type': 'notifications'}]}, row('stepsGoal', 'battery')],
    }),
    ('Paper', {
        'colors': named('cream', 'rust'),
        'units': {'clock': '12', 'temp': 'C', 'date': 'DM'}, 'timeAlign': 'center', 'seconds': 'off',
        'rows': [row('fullDate'), clock('RIO'), {'items': [{'type': 'weatherHere'}]}, row('countdown', 'date'),
                 time_row('PAR'), row('sun', 'hiLo'), row('steps', 'activeTime', 'calories')],
        'countdown': {'label': 'XMS', 'at': '2026-12-25T00:00'},
    }),
    ('Trail', {
        'colors': named('darkgreen', 'lemon'),
        'rows': [row('day', 'dayNum', 'month'), clock('CPT'), row('weatherIcon', 'temperature', 'hiLo'), row('sun', 'week'),
                 row('steps', 'distance'), place_row('REK'), row('stepsGoal', 'battery')],
    }),
    ('Ice', {   # the clock in Sydney: often already tomorrow, so another day and date
        'colors': named('sky', 'ocean', all_accent=False),
        'rows': [clock('SYD'), row('day', 'date'), compact_times('REK', 'TYO'), compact_times('NYC', 'CPT'),
                 compact_places('REK', 'TYO'), time_row('REK', 'weather'), row('steps', 'battery')],
    }),
]


def extra_row(face):
    """The round watch's 9-row form of a face, as it starts (settings.js baseFor): the battery
    alone in the extra bottom row (moved from its row), and only the day (the first item) in the
    short top row."""
    import copy
    f = copy.deepcopy(face)
    rows = [dict(r, items=[x for x in r['items'] if x != 'battery']) if len(r['items']) > 1 else r for r in f['rows']]
    if all(isinstance(x, str) for x in rows[0]['items']) and len(rows[0]['items']) > 1:
        rows[0] = dict(rows[0], items=rows[0]['items'][:1])
    f['rows'] = rows + [row('battery')]
    return f


# The round watch's own: its 9 rows (the extra short row at the bottom), shown before the 8-row FACES.
ROUND_FACES = [
    ('Everyday, 9 rows', lambda watch_tz: extra_row(everyday(watch_tz))),
    ('Matrix, 9 rows', extra_row(dict(FACES)['Matrix'])),
    ('Racing red, 9 rows', extra_row(dict(FACES)['Racing red'])),
]
