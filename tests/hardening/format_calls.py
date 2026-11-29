#!/usr/bin/env python3
"""Check caller-side text bounds without starting an engine."""

import argparse
from pathlib import Path
import re
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[2]
BASELINE = None


def source(path):
    path = 'src/PC/' + path
    if BASELINE:
        return subprocess.check_output(['git', 'show', f'{BASELINE}:{path}'], cwd=ROOT, text=True)
    return (ROOT / path).read_text()


class FormatCalls(unittest.TestCase):
    def test_unknown_command_reply_keeps_a_closing_quote(self):
        code = source('game_mp/g_cmds_mp.c')
        self.assertIn(r'"e \"GAME_UNKNOWNCLIENTCOMMAND\x15%.*s\""', code)
        self.assertIn(r'sizeof(response) - sizeof("e \"GAME_UNKNOWNCLIENTCOMMAND\x15\"")', code)

    def test_queued_vote_has_room_for_its_newline(self):
        for path, vote in [('game_mp/g_cmds_mp.c', 'lvl->voteString'), ('game_mp/g_main_mp.c', 'level.voteString')]:
            with self.subTest(path=path):
                code = source(path)
                self.assertIn(f'char command[sizeof({vote}) + 1];', code)
                self.assertIn(f'Com_sprintf(command, sizeof(command), "%s\\n", {vote});', code)

    def test_authorization_reply_uses_bounded_storage(self):
        code = source('server_mp/sv_client_mp.c')
        self.assertIn('I_strncpyz(game, val, sizeof(game));', code)
        self.assertEqual(code.count('Com_sprintf(s, sizeof(s), "getIpAuthorize '), 3)

    def test_match_complete_reply_uses_bounded_storage(self):
        code = source('server_mp/sv_main_mp.c')
        self.assertIn(r'Com_sprintf(response, sizeof(response), "gameCompleteStatus\n%s\n%s"', code)

    def test_scoreboard_reserves_room_for_complete_rows(self):
        code = source('game_mp/g_cmds_mp.c')
        self.assertIn('sizeof(response) - 1 - headerLength', code)
        self.assertIn('if (stringlength + j > rowLimit)', code)
        self.assertIn('Com_sprintf(response, sizeof(response), "b %i %i %i%s",', code)

    def test_fragment_assembly_caps_each_append(self):
        code = source('client_mp/cl_cgame_mp.c')
        self.assertEqual(code.count('I_strncat(bigConfigString, sizeof(bigConfigString), arg2);'), 2)
        self.assertNotIn('strcat(bigConfigString,', code)

    def test_item_mask_is_bounded_on_write_and_read(self):
        code = source('cgame_mp/cg_weapons.c')
        self.assertIn('I_strncpyz(items, CL_GetConfigString(8), sizeof(items));', code)
        self.assertIn('i < itemCount && (i >> 2) < itemBytes', code)

    def test_view_model_paths_use_destination_size(self):
        code = source('cgame_mp/cg_weapons.c')
        self.assertEqual(code.count('Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s",'), 7)
        self.assertNotRegex(code, r'\bsprintf\(modelFile,')

    def test_shellshock_path_preserves_extension(self):
        code = source('cgame_mp/cg_shellshock.c')
        self.assertIn('Com_sprintf(fullpath, sizeof(fullpath), "shock/%.*s.shock",', code)
        self.assertIn('sizeof(fullpath) - sizeof("shock/.shock")', code)

    def test_map_basename_is_bounded_before_use(self):
        code = source('qcommon/files.c')
        self.assertIn('len >= 7 &&', code)
        self.assertIn('len = sizeof(fs_map_basename) - 1;', code)

    def test_impact_diagnostics_use_bounded_storage(self):
        code = source('cgame/cg_effects_load_obj.c')
        self.assertEqual(code.count('Com_sprintf(errorMsg, sizeof(errorMsg),'), 4)
        self.assertNotIn('pszErrorMsg = va(', code)

    def test_arena_paths_use_destination_size(self):
        self.assertIn('Com_sprintf(filename, sizeof(filename), "mp/%s", dirptr);',
                      source('ui_mp/ui_gameinfo_mp.c'))

    def test_model_lod_names_use_file_and_destination_bounds(self):
        code = source('xanim/xmodel_load_obj.c')
        self.assertIn('memchr(cur, 0, (size_t)(bufEnd - cur))', code)
        self.assertIn('sizeof(config.entries[i].filename)', code)
        self.assertNotRegex(code, r'\bstrcpy\(config\.entries\[')

    def test_surface_material_name_uses_destination_size(self):
        self.assertIn('I_strncpyz(materialName, XModelGetSurfaceName(model, j, i), sizeof(materialName));',
                      source('gfx_d3d/r_model_load_obj.c'))

    def test_string_table_reader_bounds_both_line_buffers(self):
        code = source('stringed/stringed_ingame.c')
        self.assertIn('copied = STRINGED_LINE_SIZE - 1;', code)
        self.assertIn('*position = start + length;', code)
        self.assertEqual(code.count('if (!SE_CopyLine('), 2)

    def test_localized_message_bounds_each_write(self):
        code = source('stringed/stringed_hooks.c')
        self.assertIn('if (tokenLen >= sizeof(szTokenBuf))', code)
        self.assertNotRegex(code, r'\bstrcpy\((?:szTokenBuf|insertPoint|&pszString\[)')
        self.assertEqual(code.count('I_strncpyz(pszString + '), 3)
        self.assertIn('outputLen = (int)strlen(pszString);', code)

    def test_subtitle_and_server_browser_text_use_destination_size(self):
        self.assertIn('Com_sprintf(text, sizeof(text), "^1UNLOCALIZED(^7%.*s^1)^7",',
                      source('client_mp/cl_cgame_mp.c'))
        code = source('ui_mp/ui_main_mp.c')
        self.assertEqual(code.count('Com_sprintf(sharedUiInfo.serverStatus.motd, sizeof(sharedUiInfo.serverStatus.motd),'), 3)

    def test_ui_conversions_bound_output_and_keep_text_literal(self):
        code = source('ui_mp/ui_main_mp.c')
        self.assertIn('outputString[outputLength] = \'\\0\';', code)
        self.assertIn('outputLength < limit', code)
        self.assertIn('return va("%s", outputString);', code)

    def test_disconnect_formats_reason_as_text(self):
        code = source('client_mp/cl_cgame_mp.c')
        self.assertIn(r'Com_Error(ERR_SERVERDISCONNECT, "\x15%s", msg);', code)
        self.assertIn('Com_Error(ERR_SERVERDISCONNECT, "%s", msg);', code)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', help='check the source at a local Git commit')
    args = parser.parse_args()
    BASELINE = args.baseline
    unittest.main(argv=[__file__], verbosity=2)
