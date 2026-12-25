"""Check the network, menu, chat and rendering paths selected by the browser compiler."""
import argparse
import ast
import json
import mmap
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


def check_report_files(paths):
    """Reject the native crash and error destinations in the actual runtime files."""
    for path in paths:
        if path.suffix not in (".html", ".js", ".wasm") or not path.is_file():
            continue
        # A release wasm binary can be large. Search it without decoding it or
        # allocating another copy. This also covers a statically linked uploader.
        with path.open("rb") as stream:
            if not stream.read(1):
                continue
            with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
                if data.find(b"/api/telemetry/cod2x-") >= 0:
                    raise ValueError(f"{path}: native report destination in browser release")


def check_reporting(build, database, edition):
    # Native consent can default to on. Keep that implementation out even if
    # this particular link would discard its entry points.
    if any(Path(row["file"]).name == "cod2x_report.c" for row in database):
        raise ValueError(f"{edition}: native report uploader in browser compile commands")
    check_report_files(build.iterdir())


def game_rows(database):
    """The game's own compile commands. The recording reader compiles some of the same files."""
    return [row for row in database if "CMakeFiles/cod2.dir/" in
            (row.get("output") or row.get("command") or " ".join(row.get("arguments", ())))]


def preprocess(database, source):
    rows = [row for row in database if Path(row["file"]).as_posix().endswith("/" + source)]
    if len(rows) != 1:
        raise ValueError(f"{source}: expected one CMake compile command, found {len(rows)}")
    row, = rows
    args = list(row["arguments"]) if "arguments" in row else shlex.split(row["command"])
    output = args.index("-o")
    del args[output:output + 2]
    args[args.index("-c"):args.index("-c") + 1] = ["-E", "-dD"]
    return subprocess.check_output(args, cwd=row["directory"], text=True)


def check_key_labels(keys, edition):
    # These are single-byte engine strings. See the retail and Steam checks
    # in tests/fixes13/reference.py. Follow the table, not the symbol order.
    def table(name):
        match = re.search(rf'\b{name}\[\d+\]\s*=\s*\{{(.*?)\}}\s*;', keys, re.S)
        if not match:
            raise ValueError(f"{edition}: missing {name}")
        return match[1]

    names = dict(re.findall(r'^const char (str_\w+)\[\]\s*=\s*(".*");', keys, re.M))
    labels = {}
    for symbol, number in re.findall(r'&(str_\w+),\s*(0x[\da-f]+)', table('keynames_localized')):
        code = int(number, 16)
        if 0x80 <= code <= 0x93:
            if symbol not in names or code in labels:
                raise ValueError(f"{edition}: unresolved or duplicate key label {number}")
            labels[code] = ast.literal_eval(names[symbol])
    expected = "µ¿ßàáäåæçèéìñòóöøùúü"
    if labels != dict(enumerate(expected, 0x80)):
        raise ValueError(f"{edition}: unexpected extended key labels")

    french = [ast.literal_eval(s) for s in re.findall(r'^\s*(".*"),', table('frenchNumberKeysMap'), re.M)]
    if french != list("à&é\"'(-è_ç"):
        raise ValueError(f"{edition}: unexpected French number key labels")


def check_quick_message(database, edition):
    # The binding, cgame handler and popup must agree on the retail names.
    commands = preprocess(database, "src/PC/cgame_mp/cg_consolecmds_mp.c")
    client = preprocess(database, "src/PC/client_mp/cl_cgame_mp.c")
    # Conditional compilation can insert a line directive before the opening brace.
    client = re.sub(r"^#.*$", "", client, flags=re.MULTILINE)
    bindings = re.findall(r'\{\s*"([^"]+)"\s*,\s*CG_QuickMessage_f\s*\}', commands)
    popup = re.findall(r'\bCL_Popup\s*\(\s*"([^"]+)"\s*\)', commands)
    routes = re.findall(r'I_stricmp\s*\(\s*menu\s*,\s*"([^"]+)"\s*\)\s*==\s*0\s*\)\s*\{\s*'
                        r'UI_SetActiveMenu\s*\(\s*8\s*\)', client)
    if bindings != ["mp_QuickMessage"] or popup != ["UIMENU_WM_QUICKMESSAGE"] or routes != popup:
        raise ValueError(f"{edition}: quick message binding {bindings}, popup {popup}, menu 8 {routes}")


def check_menu_handlers(source, edition):
    # The 1.3 menu files select these controls by number. A shifted draw
    # table can leave a working filter with a blank value.
    def cases(function):
        body = re.search(rf"\b{function}\s*\([^;{{}}]*\)\s*\{{(.*?)^\}}", source, re.M | re.S)
        if not body:
            raise ValueError(f"{edition}: missing {function}")
        parts = re.split(r"\bcase\s+(0x[\da-fA-F]+|\d+)\s*:", body[1])
        return {int(number, 0): code for number, code in zip(parts[1::2], parts[2::2])}

    draw = cases("UI_OwnerDraw")
    action = cases("UI_OwnerDrawHandleKey")
    # Replacing the menu anchors with zero only works for default rectangles.
    # Check both the busy and idle versions of the refresh line.
    for number in (205, 220, 222, 245, 247, 250, 253, 270):
        calls = re.findall(r"\bUI_DrawText\s*\(([^;]+)\);", draw.get(number, ""))
        if len(calls) != (2 if number == 247 else 1):
            raise ValueError(f"{edition}: unexpected text draws in menu case {number}")
        for call in calls:
            anchors = re.sub(r"\s+", "", call).split(",")[5:7]
            if anchors not in (["*(int*)&rect[4]", "*(int*)&rect[5]"], ["horzAlign", "vertAlign"]):
                raise ValueError(f"{edition}: missing menu alignment in case {number}")
    for number, marker, setting in (
        (220, "netSources", "ui_netSource"),
        (245, "ui_netGameType", "ui_netGameType"),
        (247, "EXE_REFRESHTIME", None),
        (250, "Display_KeyBindPending", None),
        (253, "joinGameTypes", "ui_joinGameType"),
        (254, "previewMovie", None),
        (255, "UI_DrawMapPreview", None),
        (265, "UI_DrawRecordLevel", None),
    ):
        code = draw.get(number, "")
        if not re.search(rf"\b{marker}\b", code):
            raise ValueError(f"{edition}: expected {marker} in menu drawing case {number}")
        if setting and not re.search(rf"\bDvar_SetInt\s*\(\s*{setting}\s*,", action.get(number, "")):
            raise ValueError(f"{edition}: expected {setting} in menu input case {number}")


def check_server_fields(client, host, replies, edition):
    # The last 1.3 field was absent on wasm32 even though the client reads it.
    info = re.search(r"\bvoid\s+SVC_Info\s*\([^;{}]*\)\s*\{(.*?)^\}", replies, re.M | re.S)
    keys = re.findall(r'Info_SetValueForKey\s*\(\s*infostring\s*,\s*"(\w+)"', info[1]) if info else []
    expected = ("challenge protocol hostname mapname clients sv_maxclients gametype pure minPing maxPing "
                "game sv_allowAnonymous con_disabled pswrd ff kc hw mod voice pb run").split()
    if keys != expected:
        raise ValueError(f"{edition}: unexpected server info fields {keys!r}")
    # Server Info reads the host's protocol dvar via getstatus. The initial
    # list query is separate and always uses the stock connection protocol.
    if 'Info_SetValueForKey(infostring,"protocol",va("%i",0x76))' not in re.sub(r"\s+", "", info[1]):
        raise ValueError(f"{edition}: getinfo must report protocol 118")
    init = re.sub(r"\s+", "", host)
    # com_sv_running already points to the dvar. Another dereference reads its name.
    shutdown = re.search(r"\bvoid\s+SV_Shutdown\s*\([^;{}]*\)\s*\{(.*?)^\}", host, re.M | re.S)
    if not shutdown or 'if(!com_sv_running||!com_sv_running->current.enabled)return;' not in re.sub(r"\s+", "", shutdown[1]):
        raise ValueError(f"{edition}: shutdown must check the server running flag")
    registration = ('intprotocol=Cod2x_HostRevision()>=6?120:118;'
                    'Dvar_RegisterInt("protocol",protocol,protocol,protocol,0x1044)'
                    if edition == "cod2x" else 'Dvar_RegisterInt("protocol",0x76,0x76,0x76,0x1044)')
    if registration not in init:
        raise ValueError(f"{edition}: unexpected server status protocol")
    for source, name, flags in ((client, 'cl_punkbuster', '0x1053'), (host, 'sv_punkbuster', '0x1055')):
        if not re.search(rf'Dvar_RegisterBool\s*\(\s*"{name}"\s*,\s*0\s*,\s*{flags}\s*\)', source):
            raise ValueError(f"{edition}: expected a read-only {name} setting")


def check_host_authorization(host, edition):
    # The browser's host and guest both use the authorization service on
    # port 20700. The historical i386 host selected a different port.
    ports = re.findall(r"svsLocal->authorizeAddress.port=([^;]+);", host)
    if ports != ["(unsignedshort)((20700>>8)|(20700<<8))"]:
        raise ValueError(f"{edition}: unexpected listen server authorization port {ports}")

    # An int flags parameter here traps in the optimized server before the
    # first authorization request. Require the shared registration header.
    if "#defineCOD2_DVAR_REGISTER_H" not in host:
        raise ValueError(f"{edition}: listen server missing dvar_register.h")


def check_snapshot_paths(database, edition):
    # Test the selected code. Both versions coexist in the source files.
    checks = {
        "client_mp/cl_parse_mp.c": ["slot->p_serverTime <= snapTime"],
        "client_mp/cl_input.c": ["connectElapsed = cls.realtime - clc->lastPacketSentTime",
                                 "if (cls.downloadTempName[0])",
                                 "Sys_IsLANAddress(clc->netchan.remoteAddress)"],
        "cgame_mp/cg_snapshot_mp.c": ["nextSnap)->ps.pm_flags & 0x400000"],
        "cgame_mp/cg_playerstate_mp.c": ["i <= ops->eventSequence - 4"],
        "cgame_mp/cg_draw_mp.c": ["const float *fade = CG_FadeColor(cg->centerPrintTime, totalMsec, 100)",
                                 "FontHandle font = UI_GetFontHandle(0, 5.0f / 24.0f)",
                                 "cg->nextSnap->ps.eFlags & 0x100000"],
        "server_mp/sv_snapshot_mp.c": ["newnum = svs.nextArchivedSnapshotFrames - sv_fps->current.integer",
                                       "svs.nextArchivedSnapshotBuffer = bufOffset + msgDataLen",
                                       "int rate = sv_fps->current.integer",
                                       "fps = SV_DvarIntLocal((byte *)sv_fps_dvar)",
                                       "client->deltaMessage > 0 && client->state == 4",
                                       "if (client->rateDelayed)"],
    }
    for path, expressions in checks.items():
        code = re.sub(r"\s+", "", preprocess(database, "src/PC/" + path))
        for expression in expressions:
            if re.sub(r"\s+", "", expression) not in code:
                raise ValueError(f"{edition}: missing {expression} in {path}")

    # Sending a gamestate sets CS_PRIMED before the client receives it.
    # A missing fragment must still allow a resend on the next map.
    host = re.sub(r"\s+", "", preprocess(database, "src/PC/server_mp/sv_client_mp.c"))
    check_host_authorization(host, edition)
    if "cl->messageAcknowledge<=cl->gamestateMessageNum||cl->state==4" not in host:
        raise ValueError(f"{edition}: missing active client check on gamestate resend")
    if "cl->netchan.unsentFragments||cl->state==3" in host:
        raise ValueError(f"{edition}: primed client cannot recover a lost gamestate")


def check_zpam_download(client, parser, edition):
    parser = re.sub(r"^#.*$", "", parser, flags=re.M)
    detached = re.search(r'if\s*\(cls\.wwwDlDisconnected\)\s*\{([^{}]*"reconnect\\n"[^{}]*)\}', parser)
    if not detached or not re.search(r"cls\.downloadList\[0\]\s*=\s*'\\0';\s*Cbuf_ExecuteText", detached[1]):
        raise ValueError(f"{edition}: a disconnected download can start another file before reconnect")
    # A direct file has no server redirect to acknowledge. A failed
    # attempt must restart the normal server download with the remote name.
    for source, pattern in (
        (client, r'if\s*\(CL_Cod2xDirectDownload\(localName,\s*remoteName\)\)'),
        (client, r'Cod2x_ZpamDirectEnd\(1\)'),
        (parser, r'if\s*\(!Cod2x_ZpamDirectActive\(\)\)\s*CL_AddReliableCommand\("wwwdl done"\)'),
        (parser, r'Cod2x_ZpamDirectRemote\(\)[^{}]*CL_BeginDownload\(localName,\s*remoteName\)'),
    ):
        if len(re.findall(pattern, source)) != int(edition == 'cod2x'):
            raise ValueError(f"{edition}: unexpected zPAM download path {pattern}")


def check_voice_routing(client, edition):
    # Both clients consume the voice command. Only stock opens a decoder.
    branch = re.search(r'\bif\s*\([^;{}]*\bcmd\s*,[^;{}]*"v"\s*\)\s*==\s*0\s*\)\s*\{([^{}]*)\}', client)
    code = re.sub(r"^\s*#.*$", "", branch[1], flags=re.M) if branch else ""
    playback = "CL_VoicePacket(msg);" if edition == "stock" else ""
    if re.sub(r"\s+", "", code) != playback + "result=1;gotofinish;":
        raise ValueError(f"{edition}: unexpected voice command routing")


def check_voice_host(server, edition):
    # Listen servers relay other players' frames even when the host client
    # has voice disabled. The wire command must match CL_ConnectionlessPacket.
    body = re.search(r'\bSV_SendClientVoiceData\s*\([^;{}]*\)\s*\{(.*?)^\}', server, re.M | re.S)
    commands = re.findall(r'\bMSG_WriteString\s*\(\s*&msg\s*,\s*"([^"]*)"\s*\)', body[1]) if body else []
    if commands != ['v']:
        raise ValueError(f"{edition}: unexpected hosted voice command {commands!r}")


def check_shadow_commands(producers, backend, edition):
    # The render loop calls the table directly. A NULL entry compiles and
    # only fails when the scene contains a character casting a shadow.
    def code(source):
        return re.sub(r"^\s*#.*$", "", source, flags=re.MULTILINE)

    table = re.search(r"\bRB_RenderCommandTable\s*\[\d*\][^;{}]*=\s*\{([^{}]+)\}", code(backend))
    if not table:
        raise ValueError(f"{edition}: missing render command table")
    slots = [entry.strip() for entry in table[1].split(",")]
    for name, allocation, handler in (
        ("R_AddCmdShadowCookie", r"R_AllocCriticalCmd\s*\(sizeof\(\*cmd\),\s*(\d+)\)", "RB_SetShadowCookieCmd"),
        ("R_AddCmdBlurShadowCookie", r"R_AllocCmd\s*\(sizeof\(GfxCmdHeader\),\s*0,\s*(\d+)\)", "RB_BlurShadowCookieCmd"),
    ):
        body = re.search(rf"\b{name}\s*\([^;{{}}]*\)\s*\{{([^{{}}]*)\}}", code(producers))
        match = body and re.search(allocation, body[1])
        if not match:
            raise ValueError(f"{edition}: missing {name} command allocation")
        command = int(match[1])
        if command >= len(slots) or slots[command] != handler:
            raise ValueError(f"{edition}: {name} issues command {command}, expected {handler} in that slot")


def check_profile_settings(client, renderer, edition):
    # The two editions share startup rates. The higher CoD2x limits are
    # available to players and the match policy without forcing them at boot.
    extended = edition == "cod2x"
    expected = {
        "cl_maxpackets": ("Int", "30,10,125,0x1001" if extended else "30,10,100,0x1001"),
        "snaps": ("Int", "20,1,40,0x1003" if extended else "20,1,30,0x1003"),
        "rate": ("Int", "5000,1000,25000,0x1003"),
        "motd": ("String_mac", '"",0x1000'),
        "cl_profileTextHeight": ("Int", "16,1,100,0x1000"),
        # A video restart re-registers the language. Keep Czech selectable.
        "loc_language": ("Int", "0,0,14,0x1021"),
        "r_lodScale": ("Float", "1.0f,0.0f,1.0f,0x2001" if extended else "1.0f,1.0f,4.0f,0x2080"),
        "r_lodBias": ("Float", "0.0f,-1000.0f,0.0f,0x2080"),
    }
    for name, registration in expected.items():
        source = renderer if name.startswith("r_") else client
        pattern = (rf'\bDvar_Register(\w+)\s*\(\s*(?:\(const char \*\)\s*)?'
                   rf'"{name}"\s*,\s*([^;]+?)\s*\)\s*;')
        found = [(kind, re.sub(r"\s+", "", args)) for kind, args in re.findall(pattern, source)]
        if found != [registration]:
            raise ValueError(f"{edition}: unexpected {name} registration {found!r}, expected {registration!r}")


def check_address_display(database, client, commands, edition):
    # Both measurement and drawing must see the same display text.
    font = preprocess(database, "src/PC/gfx_d3d/r_font.c")
    checks = [
        (client, r"Cod2x_HideServerIpFrame\s*\(\s*clc_p", 1),
        (client, r"if\s*\(\s*Cod2x_HideServerIp\s*\(", 1),
        (font, r"text\s*=\s*Cod2x_HideIpText\s*\(", 1),
        (font, r"string\s*=\s*Cod2x_HideIpCells\s*\(", 2),
        (commands, r"text\s*=\s*Cod2x_HideIpText\s*\(", 1),
    ]
    if edition == "cod2x":
        features = preprocess(database, "src/PC/qcommon/cod2x_features.c")
        checks.append((features, r'Dvar_RegisterBool\s*\(\s*"cl_hideServerIp"\s*,\s*0\s*,\s*0x1001\s*\)', 1))
    for source, pattern, count in checks:
        if len(re.findall(pattern, source)) != (count if edition == "cod2x" else 0):
            raise ValueError(f"{edition}: unexpected server address display path {pattern}")


def check(build, edition):
    database = json.loads((build / "compile_commands.json").read_text())
    check_reporting(build, database, edition)
    database = game_rows(database)
    keys = preprocess(database, "src/PC/client_mp/cl_keys_mp.c")
    if not re.search(r"^#define __EMSCRIPTEN__ 1$", keys, re.MULTILINE):
        raise ValueError(f"{edition}: expected an Emscripten compile command")
    for source in ("src/PC/qcommon/msg_mp.c", "src/PC/qcommon/huffman.c", "src/PC/universal/q_shared.c"):
        if not re.search(r"^#define COD2_NET_BOUNDS 1$", preprocess(database, source), re.MULTILINE):
            raise ValueError(f"{edition}: network bounds disabled in {source}")
    check_key_labels(keys, edition)
    check_quick_message(database, edition)
    handlers = re.findall(r"\buiWantsKey\s*=\s*([^;]+);", keys)
    expected = "bypassMouseInput?UI_checkKeyExec(key):1"
    if [re.sub(r"\s+", "", expr) for expr in handlers] != [expected]:
        raise ValueError(f"{edition}: unexpected retail menu key handler {handlers!r}")
    check_menu_handlers(preprocess(database, "src/PC/ui_mp/ui_main_mp.c"), edition)
    client = preprocess(database, "src/PC/client_mp/cl_main_mp.c")
    check_profile_settings(client, preprocess(database, "src/PC/gfx_d3d/r_dvars.c"), edition)
    check_server_fields(client, preprocess(database, "src/PC/server_mp/sv_init_mp.c"),
                        preprocess(database, "src/PC/server_mp/sv_main_mp.c"), edition)
    check_snapshot_paths(database, edition)
    check_zpam_download(client, preprocess(database, "src/PC/client_mp/cl_parse_mp.c"), edition)
    check_voice_routing(client, edition)
    check_voice_host(preprocess(database, "src/PC/server_mp/sv_voice_mp.c"), edition)
    chat = preprocess(database, "src/PC/cgame_mp/cg_servercmds_mp.c")
    # Match the call at the localization boundary, excluding header declarations.
    protected = re.findall(r"\bSEH_LocalizeTextMessage\s*\(\s*Cod2x_EscapeChatPlaceholder\s*\(", chat)
    stock = re.findall(r"\bSEH_LocalizeTextMessage\s*\(\s*CG_Argv\s*\(\s*1\s*\)", chat)
    if (len(protected), len(stock)) != ((1, 0) if edition == "cod2x" else (0, 1)):
        raise ValueError(f"{edition}: unexpected protected/direct chat localization counts "
                         f"{len(protected)}/{len(stock)}")
    commands = preprocess(database, "src/PC/gfx_d3d/r_rendercmds.c")
    check_address_display(database, client, commands, edition)
    check_shadow_commands(commands, preprocess(database, "src/PC/gfx_d3d/rb_backend.c"), edition)
    print(f"{edition}: network bounds, snapshots, retail menu drawing, quick messages, key routing, key labels, voice routing, chat localization and shadow dispatch passed")


def check_signatures(build, edition):
    """Every call fits the function it reaches.

    The release build joins all files before it looks at them, and then puts a
    trap where a call and its function disagree. The page stops there, in the
    middle of a game. A build of separate files compares the two and says so.
    It takes the settings of the finished build, and under a minute.
    """
    settings = [f"-D{line}" for line in (build / "CMakeCache.txt").read_text().splitlines()
                if re.match(r"(?:COD2_\w+|CMAKE_BUILD_TYPE):", line) and "COD2_WEB_CHECK_SIGNATURES" not in line]
    source = re.search(r"^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$", (build / "CMakeCache.txt").read_text(), re.M)[1]
    with tempfile.TemporaryDirectory(prefix="cod2-signatures-") as folder:
        for command in (["emcmake", "cmake", "-S", source, "-B", folder, *settings, "-DCOD2_WEB_CHECK_SIGNATURES=ON"],
                        ["cmake", "--build", folder, "--parallel", str(min(4, os.cpu_count() or 1))]):
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                found = [line for line in (done.stdout + done.stderr).splitlines()
                         if re.search("mismatch|error|>>> defined", line)]
                raise ValueError(f"{edition}: a call does not fit its function, or the build of separate files failed\n"
                                 + "\n".join(found[:40] or done.stderr.splitlines()[-20:]))
    print(f"{edition}: every call fits its function")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stock", type=Path, required=True)
    parser.add_argument("--cod2x", type=Path, required=True)
    options = parser.parse_args()
    try:
        for edition, build in vars(options).items():
            check(build, edition)
            check_signatures(build, edition)
        # Both read the sources, once for both editions.
        for test in ("start_values.py", "call_types.py"):
            subprocess.run([sys.executable, "-B", str(Path(__file__).resolve().parents[2] / "tests/browser" / test)], check=True)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
