"""What the relay counts, and what it says about an error: numbers and places in its code, nothing of a person.

Every name here is fixed. An address, a server, a file or a name of a player
has no way into a count, because nothing that arrives is ever used as one. An
error names its kind and the line of the relay it came from. Its message can
hold what somebody sent, so it is left out.
"""
import asyncio
import re
from pathlib import Path
import time

from aiohttp import web

HERE = Path(__file__).resolve().parent

# How each join, key check, download and match can end.
NAMES = {
    'server_checks': ('listed', 'answered', 'silent', 'network', 'name', 'port', 'address', 'invalid', 'busy', 'full'),
    'joins': ('worked', 'unanswered', 'site_full', 'too_many_from_one_address', 'no_key_seen',
              'server_full', 'password', 'version', 'key', 'banned', 'ping', 'other'),
    'keys': ('new', 'known', 'too_many', 'unreadable'),
    # Somebody the key server refused at first, and how the second try went with no other key beside theirs.
    'key_turns': ('let_in', 'refused', 'unanswered'),
    # A player on a server whose line broke: the place waited, the page came back to it, or nobody did.
    'places': ('kept', 'back', 'gone'),
    'match_keys': ('accepted', 'denied', 'other'),
    'downloads': ('whole', 'left', 'broken_off', 'refused', 'not_found', 'host_failed'),
    'releases': ('whole', 'left', 'broken_off', 'refused', 'not_found', 'host_failed'),
    'steam_sessions': ('ended', 'full', 'one_each', 'no_server', 'not_sealed', 'too_long'),
    'steam_files': ('whole', 'left', 'broken_off', 'refused', 'not_found', 'host_failed'),
    'matches': ('opened', 'site_full', 'no_port', 'too_many_from_one_address', 'failed'),
    'errors': ('unexpected',),
}
# The words of the game and of CoD2x in a server's refusal, most telling first.
REFUSALS = ((b'serverisfull', 'server_full'), (b'password', 'password'), (b'different_ver', 'version'),
            (b'cdkey', 'key'), (b'banned', 'banned'), (b'ping_only', 'ping'))
# A download that broke off after its first bytes has the status of a good one.
BROKEN_OFF = web.RequestKey('broken_off', bool)
ERROR_INTERVAL = 60


def refusal(packet):
    text = packet[:512].lower()
    return next((reason for word, reason in REFUSALS if word in text), 'other')


def journal(line):
    print(line, flush=True)


class Counts:
    def __init__(self, say=None):
        self.started = time.monotonic()
        self.ended = {kind: dict.fromkeys(names, 0) for kind, names in NAMES.items()}
        self.most = {'connections': 0, 'matches': 0, 'busy_percent': 0}
        self.say = say
        self.said = {}

    def add(self, kind, name):
        self.ended[kind][name] += 1

    def reached(self, name, number):
        self.most[name] = max(self.most[name], number)

    def report(self, **now):
        return {'seconds': round(time.monotonic() - self.started), 'now': now, 'most': self.most, **self.ended}

    def error(self, error):
        """One line for an error nobody expected. The same place speaks once a minute, or a fault could fill the disk."""
        while isinstance(error, BaseExceptionGroup):
            error = error.exceptions[0]
        self.add('errors', 'unexpected')
        place = type(error).__name__, *where(error)
        now = time.monotonic()
        before, missed = self.said.get(place, (None, 0))
        if before is not None and now - before < ERROR_INTERVAL:
            self.said[place] = before, missed + 1
            return
        self.said[place] = now, 0
        if not self.say:
            return
        kind, file, line, function = place
        self.say(f'relay error: {kind} at {file}:{line} in {function}' + (f', {missed} more before' if missed else ''))

    def task_ended(self, task):
        """For work in the background, whose end nobody waits for."""
        if not task.cancelled() and not expected(task.exception()):
            self.error(task.exception())

    def loop_error(self, loop, context):
        """What asyncio would write itself, with the values in it."""
        error = context.get('exception')
        if error is not None and not expected(error):
            self.error(error)

    @web.middleware
    async def requests(self, request, handler):
        """Count how files ended, and report what a handler did not expect."""
        kind = file_kind(request)
        try:
            response = await handler(request)
        except web.HTTPException as answer:
            if kind:
                self.add(kind, 'not_found' if answer.status == 404 else 'refused')
            raise
        except asyncio.CancelledError:
            if kind:
                self.add(kind, 'left')
            raise
        except Exception as error:
            if kind:
                self.add(kind, 'broken_off')
            if not expected(error):
                self.error(error)
            raise
        if kind:
            self.add(kind, 'broken_off' if request.get(BROKEN_OFF) else 'whole' if response.status in (200, 206) else
                     'not_found' if response.status in (404, 410) else 'host_failed')
        return response


def file_kind(request):
    if request.method == 'GET' and (request.path == '/archive' or request.path.startswith('/match/files/')):
        return 'downloads'
    if re.match(r'/steam/(list|piece)/', request.path):
        return 'steam_files'
    # The question which release is offered is no download.
    return 'releases' if re.match(r'/release/(cod2x-files$|zpam[34]/)', request.path) else None


def expected(error):
    """Somebody closed the page or lost the connection."""
    return error is None or isinstance(error, (ConnectionError, asyncio.CancelledError))


def where(error):
    """The innermost line of the relay's own code, never one of a library."""
    found, trace = ('elsewhere', 0, 'a library'), error.__traceback__
    while trace:
        code = trace.tb_frame.f_code
        path = Path(code.co_filename).resolve()
        if path.parent == HERE:
            found = path.name, trace.tb_lineno, code.co_name
        trace = trace.tb_next
    return found
