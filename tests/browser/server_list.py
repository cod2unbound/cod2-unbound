#!/usr/bin/env python3
"""Build a standalone server menu check from the active native or wasm32 functions."""
import argparse
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def functions(flags, source, names):
    text = subprocess.check_output([*flags, '-E', '-P', source], cwd=ROOT, text=True)
    for name in names.split():
        signature = re.search(r'^[\w *]+(?:__attribute__\(\(always_inline\)\)[\w *]+)?\b' + name + r'\([^;{]*\)\s*\{', text, re.M)
        if not signature:
            raise ValueError(f'{source}: missing {name}')
        # Labelled blocks also close at column zero. Ignore braces in literals.
        depth = 1
        for token in re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]', text[signature.end():]):
            if token[0] == '{':
                depth += 1
            elif token[0] == '}':
                depth -= 1
                if depth == 0:
                    yield text[signature.start():signature.end() + token.end()] + '\n'
                    break
        else:
            raise ValueError(f'{source}: unterminated {name}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--wasm', action='store_true')
    parser.add_argument('--cod2x', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    flags = ['emcc' if args.wasm else 'cc', '-std=gnu11', '-O1', '-UNDEBUG',
             '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I' + str(out),
             '-Wno-duplicate-decl-specifier', '-Wno-deprecated-non-prototype']
    if not args.wasm:
        flags.append('-DCOD2_X64=1')
    if args.cod2x:
        flags.append('-DCOD2_CODX=1')
    client = 'src/PC/client_mp/cl_main_mp.c'
    if args.wasm:
        # The linker does not check the size of an extern against a byte array.
        source = subprocess.check_output([*flags, '-E', '-P', client], cwd=ROOT, text=True)
        declaration, = re.findall(r'^extern ping_t cl_pinglist\[\d+\];', source, re.M)
        files = subprocess.check_output([*flags, '-E', '-P', 'src/PC/universal/com_files.c'], cwd=ROOT, text=True)
        base, = re.findall(r'^extern char lastValidBase\[\d+\];', files, re.M)
        subprocess.run([*flags, '-x', 'c', '-fsyntax-only', '-'], cwd=ROOT, check=True,
                       input='#include "build/web_gen/bss.c"\n' + declaration + '\n' + base + '\n', text=True)
    ui = 'src/PC/ui_mp/ui_main_mp.c'
    with (out / 'server_list_source.h').open('w') as header:
        for path, names in [
            (client, 'Host_TakeServerPing CL_UpdateDirtyPings_f' if args.wasm else 'CL_UpdateDirtyPings_f'),
            ('src/PC/universal/q_shared.c', 'Info_ValueForKey'),
            ('src/PC/client_mp/cl_main_pc_mp.c', 'CL_SetServerInfo'),
            (ui, 'UI_GetMapDisplayName UI_GetGameTypesList' if args.wasm else 'UI_GetMapDisplayName'),
            ('src/PC/client_mp/cl_ui_mp.c',
             'LAN_GetServerCount LAN_WaitServerResponse LAN_GetServerInfo LAN_GetServerPing LAN_GetServerPunkBuster '
             'LAN_MarkServerDirty LAN_ServerIsDirty LAN_CompareHostname LAN_CompareServers'),
            (ui, 'UI_ServersQsortCompare UI_InsertServerAtPosition UI_RemoveDuplicateFromFavorites '
             'UI_BinaryInsertServer UI_BuildServerDisplayList UI_AddServerStatusDvarRows UI_GetServerStatusInfo'),
        ]:
            header.writelines(functions(flags, path, names))
    with (out / 'connect_screen_source.h').open('w') as header:
        header.writelines(functions(flags, ui, 'UI_DrawConnectScreen'))
    with (out / 'download_screen_source.h').open('w') as header:
        # Use the browser's real label even in the native harness. A stand-in
        # hides truncated localization keys before the first draw call.
        data = (ROOT / 'build/web_gen/data.c').read_text()
        label, = re.findall(r'^(?:unsigned )?char dlText\[\d+\] = [^;]+;', data, re.M)
        header.write(label + '\n')
        header.writelines(functions(flags, ui, 'UI_ReadableSizeFraction UI_ReadableSize UI_ReadableSize_wrap '
                                    'UI_DrawCenteredTextAt UI_DisplayDownloadInfo'))
    controls = 'src/PC/ui_mp/ui_shared_mp.c'
    with (out / 'listbox_production.h').open('w') as header:
        header.writelines(functions(flags, controls, 'Item_ListBox_Fits Item_ListBox_HandleKey'))
    with (out / 'listbox_scroll.h').open('w') as header:
        header.writelines(functions(flags, controls, 'Item_ListBox_ThumbPosition '
                                   'Item_ListBox_HitRect Item_ListBox_OverLB'))
    with (out / 'menu_refresh_source.h').open('w') as header:
        header.writelines(functions(flags, ui, 'UI_CheckExecKey UI_SafeTranslateString UI_StartServerRefresh '
                                    'UI_ReplaceConversions UI_ReplaceConversionString'))
        header.writelines(functions(flags, controls, 'LerpColor'))
    # Exercise both refresh labels without bringing in unrelated drawing backends.
    draw, = functions(flags, ui, 'UI_OwnerDraw')
    refresh = re.search(r'case 247:(.*?)(?=\bcase |\bdefault:)', draw, re.S)
    if not refresh:
        raise ValueError('missing server refresh label')
    (out / 'refresh_label.h').write_text(refresh[1])
    with (out / 'menu_text_source.h').open('w') as header:
        header.writelines(functions(flags, ui, 'UI_DrawText UI_DrawTextWithCursor'))
    with (out / 'host_commands_source.h').open('w') as header:
        header.writelines(functions(flags, 'src/PC/server_mp/sv_ccmds_mp.c',
                                    'SV_AddOperatorCommands SV_RemoveOperatorCommands'))
    with (out / 'menu_pointer.h').open('w') as header:
        header.writelines(functions(flags, 'src/PC/ui/ui_utils.c', 'Item_SetCursorPos Menu_SetCursorItem'))
        header.writelines(functions(flags, controls, 'Item_SetFocus Item_MouseLeave Item_MouseEnter '
                                    'Rect_ContainsPoint Menu_ScriptItem Menu_HandleMouseMove Display_MouseMove '
                                    'Item_TextField_HandleKey Menu_HandleKey Menus_HandleOOBClick'))
    with (out / 'locale_fonts_source.h').open('w') as header:
        header.writelines(functions(flags, 'src/PC/ui/ui_shared_obj.c',
                                    'UI_RegisterLocaleFont UI_ParseFontAsset UI_ParseAssetGlobalDef'))
        header.write('#define TEST_PARSE_FONT(role, alias) UI_ParseFontAsset(7, 11, alias, role)\n')
    strings = 'src/PC/stringed/stringed_hooks.c'
    source = subprocess.check_output([*flags, '-E', '-P', strings], cwd=ROOT, text=True)
    table, = re.findall(r'^languageInfo_t g_languages\[\] = \{.*?^\};', source, re.M | re.S)
    with (out / 'hud_messages_source.h').open('w') as header:
        header.writelines(functions(flags, strings, 'SEH_IsJapaneseDoubleByte SEH_IsKoreanDoubleByte '
                                    'SEH_IsChineseDoubleByte SEH_IsThaiDoubleByte SEH_ReadCharFromString'))
        header.writelines(functions(flags, 'src/PC/cgame_mp/cg_main_mp.c',
                                    'CG_ReplaceDirective CG_LocalizeHudElemString CG_TranslateHudElemMessage '
                                    'CG_SafeTranslateHudElemString'))
        header.writelines(functions(flags, 'src/PC/cgame_mp/cg_servercmds_mp.c', 'CG_ServerCommandMessage'))
    with (out / 'language_source.h').open('w') as header:
        header.write(table + '\n')
        header.writelines(functions(flags, strings, 'SEH_GetLanguageName SEH_GetLanguageIndexForName '
                                    'SEH_VerifyLanguageSelection SEH_InitLanguage '
                                    'SEH_StringEd_SetLanguageStrings SEH_UpdateLanguageInfo'))
    with (out / 'numeric_fields_source.h').open('w') as header:
        header.writelines(functions(flags, 'src/PC/qcommon/common.c',
                                    'Com_GetDecimalDelimiter Com_LocalizedFloatToString'))
        header.writelines(functions([*flags, '-DCOD2_PORT_DEBUG=0'], controls,
                                    'LerpColor Item_TextField_Paint'))
    if args.wasm:
        with (out / 'profile_settings_source.h').open('w') as header:
            header.writelines(functions(flags, 'src/PC/qcommon/common.c', 'Com_ExecStartupConfigs'))
        flags += ['-sSINGLE_FILE=1', '-sWASM_ASYNC_COMPILATION=0', '-sASSERTIONS=1']
    else:
        flags += ['-fsanitize=address,undefined']
    for test in ('browser/profile_settings', 'browser/server_list', 'browser/host_commands', 'browser/connect_screen',
                 'browser/download_screen', 'browser/hud_messages', 'lp64/ui/listbox_test',
                 'browser/listbox_scroll', 'browser/menu_pointer', 'browser/menu_text',
                 'browser/menu_refresh', 'fixes13/locale_fonts', 'browser/language',
                 # export-begin: codx
                 'browser/profile_limits',
                 # export-end
                 'fixes13/numeric_fields'):
        exe = out / (Path(test).name + ('.js' if args.wasm else ''))
        extra = []
        if test == 'browser/profile_settings' and not args.wasm:
            continue
        if test in ('browser/language', 'browser/profile_settings'):
            extra.append('src/PC/universal/dvar.c')
            # Only link the dvar functions used by the language fixture.
            if not args.wasm:
                extra.extend(['-Wl,-dead_strip'] if sys.platform == 'darwin'
                             else ['-ffunction-sections', '-Wl,--gc-sections'])
        subprocess.run([*flags, f'tests/{test}.c', *extra, '-o', exe], cwd=ROOT, check=True)
        subprocess.run(['node', exe] if args.wasm else [exe], check=True)


if __name__ == '__main__':
    main()
