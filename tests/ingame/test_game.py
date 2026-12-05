"""Tests for the game driver's own logic: putting things back after a run, and the waits that must not be fooled. The
game itself is replaced by a Game whose game-facing calls are scripted."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

from fakes import (
    write_mod,
    PLAYER_AUTOSAVES,
    TASKLIST_DX11,
    TASKLIST_NONE,
    FakeClock,
    mods,
    read_files,
    rotate_autosaves,
    use_own_temp,
    write_files,
)

from bazaar_check import CheckError, files, game, tuner

CONFIG_INI = b"[CONFIG]\r\nEnableTuner = 1\r\nSyncRandSeed = 0\r\n\r\n; seed for maps\r\nMapRandSeed = 0\r\n"
STOPPED = os.path.splitext(os.path.basename(mods.STOPPED_POPUP[1]))[0]
DX11 = ["civilizationv_dx11.exe"]


class UserFolderTest(unittest.TestCase):
    def setUp(self):
        self.user = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.user)
        use_own_temp(self)
        os.makedirs(os.path.join(self.user, "MODS"))
        write_files(self.user, {files.CONFIG: CONFIG_INI})
        self.game = game.Game(say=lambda text: None, user=self.user)
        patcher = mock.patch.object(game, "game_processes", return_value=[])
        patcher.start()
        self.addCleanup(patcher.stop)

    def path(self, *parts):
        return os.path.join(self.user, *parts)


class HelpersTest(unittest.TestCase):
    def test_config_needs_the_tuner_and_logging(self):
        self.assertEqual(game.config_problems("EnableTuner = 1\r\nLoggingEnabled = 1\r\n"), [])
        self.assertEqual(game.config_problems("EnableTuner = 10\n LoggingEnabled=1\n"), ["EnableTuner = 1"])
        self.assertEqual(game.config_problems(""), ["EnableTuner = 1", "LoggingEnabled = 1"])

    def test_tasklist_names_only_the_game(self):
        self.assertEqual(game.parse_tasklist(TASKLIST_NONE), [])
        self.assertEqual(game.parse_tasklist(TASKLIST_DX11 + '"steam.exe","4632"\n'), ["civilizationv_dx11.exe"])

    def test_mod_problems_name_what_is_missing_and_what_is_still_on(self):
        wanted = [("bazaar", 6), ("template", 1)]
        enabled = [("bazaar", 6, "Bazaar"), ("other", 2, "Other Mod")]
        self.assertEqual(
            game.mod_problems(wanted, enabled), ["not switched on: template v1", "still on: Other Mod (v 2)"]
        )
        self.assertEqual(game.mod_problems(wanted, [("bazaar", 6, "B"), ("template", 1, "T")]), [])

    def test_mod_table_quotes_ids(self):
        self.assertEqual(game.mod_table([("a-b", 5), ('q"', 1)]), '{{"a-b", 5}, {"q\\"", 1}}')

    def test_a_program_running_checks_whose_output_nobody_reads_any_more_still_ends_with_its_own_exit_code(self):
        temp = use_own_temp(self)
        tools = os.path.dirname(os.path.dirname(game.__file__))
        for args, code in (
            (["-m", "bazaar_check", "--hand-back"], 1),
            ([os.path.join(tools, "release.py"), "--help"], 0),
            ([os.path.join(os.path.dirname(os.path.abspath(__file__)), "run.py"), "--play"], 2),
        ):
            read_end, write_end = os.pipe()
            os.close(read_end)
            try:
                done = subprocess.run(
                    [sys.executable, "-B"] + args,
                    cwd=tools,
                    stdin=subprocess.DEVNULL,
                    stdout=write_end,
                    stderr=subprocess.PIPE,
                    text=True,
                    env=dict(os.environ, TEMP=temp, TMP=temp, TMPDIR=temp),
                    timeout=60,
                )
            finally:
                os.close(write_end)
            with self.subTest(args=args):
                self.assertEqual((done.returncode, done.stderr), (code, ""))


class ScriptedGame(game.Game):
    """A Game whose calls to the game are recorded, and answered or failed as a test sets up. Starting it rotates the
    autosaves and switches mods on, as the real game does."""

    def __init__(self, user):
        self.said = []
        super().__init__(say=self.said.append, user=user)
        self.calls = []
        self.failing = {}

    def step(self, name, result=None):
        self.calls.append(name)
        if name in self.failing:
            raise self.failing[name]
        return result

    def start(self, timeout=300):
        with open(self.path(files.CONFIG), "rb") as f:
            self.config_at_start = f.read()
        self.started = 1000.0
        rotate_autosaves(self.files.user)
        write_files(self.files.user, {files.MODS_DATABASE: b"the check's mods"})
        self.step("start")

    def quit(self, timeout=120):
        self.step("quit")


class SessionTest(UserFolderTest):
    def scripted(self, **failing):
        g = ScriptedGame(self.user)
        g.failing = failing
        write_files(self.path(files.AUTOSAVES), PLAYER_AUTOSAVES)
        write_files(self.user, {files.MODS_DATABASE: b"the player's mods"})
        return g

    def autosaves(self):
        return read_files(self.path(files.AUTOSAVES))

    def mods(self):
        return read_files(self.user)[files.MODS_DATABASE]

    def copies_folder(self, g):
        """Where the session said it kept the copies; removed when the test ends."""
        (folder,) = [m.group(1) for m in map(re.compile(r"^copies of .+ are kept in (.+) until").match, g.said) if m]
        self.addCleanup(shutil.rmtree, folder, True)
        return folder

    def test_a_good_run_puts_everything_back_once_the_game_has_closed(self):
        g = self.scripted()
        with game.session(g, 7):
            g.step("check")
        self.assertEqual(g.calls, ["start", "check", "quit"])
        self.assertEqual(g.config_at_start, CONFIG_INI.replace(b"Seed = 0", b"Seed = 7"))
        self.assertEqual(read_files(self.user)[files.CONFIG], CONFIG_INI)
        self.assertEqual(self.mods(), b"the player's mods")
        self.assertEqual(self.autosaves(), PLAYER_AUTOSAVES)
        self.assertFalse(os.path.exists(self.copies_folder(g)))
        self.assertEqual(
            g.said[-1], "back as before this run: Mods menu choices, plugin order, config.ini and autosaves"
        )

    def test_a_windowed_run_starts_the_game_in_a_window_and_puts_the_setting_back(self):
        write_files(self.user, {files.GRAPHICS: b"FullScreen = 1\r\n"})
        g = self.scripted()
        with game.session(g, 1, windowed=True):
            self.assertEqual(read_files(self.user)[files.GRAPHICS], b"FullScreen = 0\r\n")
        self.assertEqual(read_files(self.user)[files.GRAPHICS], b"FullScreen = 1\r\n")
        self.assertTrue(g.said[-1].endswith("config.ini, GraphicsSettingsDX11.ini and autosaves"))

    def test_a_game_handed_to_the_player_is_left_for_them_to_close(self):
        g = self.scripted()
        with game.session(g, 1):
            g.handed_over = True
        self.assertEqual(g.calls, ["start"])
        self.assertEqual((self.mods(), self.autosaves()), (b"the player's mods", PLAYER_AUTOSAVES))

    def test_the_mods_a_run_installs_go_and_the_ones_it_replaced_come_back(self):
        g = self.scripted()
        write_mod(self.path("MODS", "Kept Mod"), "kept", content=[("Kept.lua", "the player's")])
        checked = write_mod(self.path("build", "Kept Mod"), "kept", content=[("Kept.lua", "the check's")])
        added = write_mod(self.path("build", "Added Mod"), "added")
        staged = g.files.stage_all([checked, added], self.user)
        with game.session(g, 1, staged) as expected:
            self.assertEqual(expected, [checked, added])
            self.assertEqual(sorted(os.listdir(self.path("MODS"))), ["Added Mod", "Kept Mod"])
            self.assertEqual(read_files(self.path("MODS", "Kept Mod"))["Kept.lua"], b"the check's")
        self.assertEqual(os.listdir(self.path("MODS")), ["Kept Mod"])
        self.assertEqual(read_files(self.path("MODS", "Kept Mod"))["Kept.lua"], b"the player's")

    def test_the_saves_a_run_makes_go_and_the_ones_it_replaced_come_back(self):
        g = self.scripted()
        write_files(self.user, {files.save_rel("Kept"): b"the player's"})
        with game.session(g, 1, saves=["Kept", "New"]):
            write_files(self.user, {files.save_rel("Kept"): b"the check's", files.save_rel("New"): b"the check's"})
        self.assertEqual(read_files(self.user)[files.save_rel("Kept")], b"the player's")
        self.assertFalse(os.path.exists(self.path(files.save_rel("New"))))

    def test_a_failing_check_still_puts_everything_back_and_keeps_its_error(self):
        g = self.scripted()
        with self.assertRaisesRegex(CheckError, "turn 1 cannot end"):
            with game.session(g, 1):
                raise CheckError("turn 1 cannot end")
        self.assertEqual(g.calls[-1], "quit")
        self.assertEqual((self.mods(), self.autosaves()), (b"the player's mods", PLAYER_AUTOSAVES))

    def test_a_problem_putting_things_back_after_a_good_run_is_an_error(self):
        g = self.scripted(quit=CheckError("Civilization V closing did not happen"))
        with self.assertRaisesRegex(CheckError, "close Civilization V by hand"):
            with game.session(g, 1):
                pass

    def test_a_game_that_will_not_close_keeps_the_copies_of_what_it_holds(self):
        g = self.scripted(quit=CheckError("Civilization V closing did not happen"))
        with mock.patch.object(game, "game_processes", return_value=["civilizationv_dx11.exe"]):
            with self.assertRaisesRegex(
                CheckError, "these wait to be put back: Mods menu choices, config.ini and autosaves; the copies stay"
            ):
                with game.session(g, 1):
                    pass
        seeded = CONFIG_INI.replace(b"Seed = 0", b"Seed = 1")
        self.assertEqual((self.mods(), read_files(self.user)[files.CONFIG]), (b"the check's mods", seeded))
        folder = self.copies_folder(g)
        self.assertEqual(read_files(os.path.join(folder, "auto")), PLAYER_AUTOSAVES)
        self.assertEqual(read_files(folder)["Civ5ModsDatabase.db"], b"the player's mods")
        self.assertEqual(read_files(folder)["config.ini"], CONFIG_INI)

    def test_a_failed_start_leaves_the_autosaves_it_never_touched(self):
        g = self.scripted(start=CheckError("Steam started civilizationv.exe"))
        since = {"AutoSave_0004 BC-3820.Civ5Save": b"saved while the check started"}

        def start(timeout=300):
            write_files(self.path(files.AUTOSAVES), since)
            g.step("start")

        g.start = start
        with self.assertRaisesRegex(CheckError, "Steam started"):
            with game.session(g, 1):
                pass
        self.assertEqual(g.calls, ["start"])
        self.assertEqual(self.autosaves(), dict(PLAYER_AUTOSAVES, **since))
        self.assertEqual(read_files(self.user)[files.CONFIG], CONFIG_INI)
        self.assertFalse(os.path.exists(self.copies_folder(g)))
        self.assertEqual(len(g.said), 1)

    def test_ctrl_c_while_the_game_starts_says_to_close_it(self):
        g = self.scripted()

        def start(timeout=300):
            g.started = 1000.0
            raise KeyboardInterrupt

        g.start = start
        with mock.patch.object(game, "game_processes", return_value=["civilizationv_dx11.exe"]):
            with self.assertRaises(KeyboardInterrupt):
                with game.session(g, 1):
                    pass
        self.assertEqual(g.said[-1], "close Civilization V by hand")
        self.copies_folder(g)

    def test_a_second_ctrl_c_while_putting_things_back_still_puts_the_files_back(self):
        g = self.scripted(quit=KeyboardInterrupt())
        with self.assertRaises(KeyboardInterrupt):
            with game.session(g, 1):
                raise CheckError("turn 1 cannot end")
        self.assertEqual((self.mods(), self.autosaves()), (b"the player's mods", PLAYER_AUTOSAVES))
        self.assertEqual(g.calls.count("quit"), 1)

    def test_an_unexpected_error_closing_the_game_tries_once_more(self):
        g = self.scripted(quit=ValueError("a mistake in the check"))
        with self.assertRaisesRegex(ValueError, "a mistake in the check"):
            with game.session(g, 1):
                pass
        self.assertEqual(g.calls.count("quit"), 2)
        self.assertEqual((self.mods(), self.autosaves()), (b"the player's mods", PLAYER_AUTOSAVES))

    def test_a_game_left_running_is_named_and_what_it_holds_left_alone(self):
        g = self.scripted(quit=KeyboardInterrupt())
        with mock.patch.object(game, "game_processes", return_value=["civilizationv_dx11.exe"]):
            with self.assertRaises(KeyboardInterrupt):
                with game.session(g, 1):
                    pass
        self.assertEqual(g.said[-1], "close Civilization V by hand")
        self.assertEqual(self.mods(), b"the check's mods")
        self.assertNotEqual(self.autosaves(), PLAYER_AUTOSAVES)
        folder = self.copies_folder(g)
        self.assertTrue(any(said.startswith("the copies stay in %s, " % folder) for said in g.said))


class StartTest(UserFolderTest):
    def started(self, *processes, connect=None):
        with open(self.path("config.ini"), "w") as f:
            f.write("EnableTuner = 1\nLoggingEnabled = 1\n")
        with (
            mock.patch.object(game, "game_processes", side_effect=[[]] + list(processes)),
            mock.patch.object(game.os, "startfile", create=True),
            mock.patch.object(self.game.tuner, "connect", side_effect=connect),
            mock.patch.object(self.game, "menu_ready", return_value=True),
            mock.patch.object(self.game, "quit") as self.quit,
            mock.patch.object(game, "time", FakeClock()),
        ):
            self.game.start()

    def test_a_game_that_closes_as_it_starts_is_named(self):
        with self.assertRaisesRegex(CheckError, "closed as it started"):
            self.started(["civilizationv_dx11.exe"], [])

    def test_the_directx_9_version_is_refused_and_closed(self):
        with self.assertRaisesRegex(CheckError, "civilizationv.exe, not the DirectX 11 version"):
            self.started(["civilizationv.exe"], ["civilizationv.exe"])
        self.quit.assert_called_once_with(60)

    def test_a_game_that_does_not_answer_is_closed(self):
        with self.assertRaisesRegex(tuner.TunerError, "refused"):
            self.started(DX11, DX11, connect=tuner.TunerError("the game refused the connection"))
        self.quit.assert_called_once_with(60)


class StartedSessionTest(UserFolderTest):
    def test_a_session_starts_the_game_with_its_own_copies_made(self):
        write_files(self.user, {files.CONFIG: CONFIG_INI + b"LoggingEnabled = 1\r\n"})
        dx11 = ["civilizationv_dx11.exe"]
        with (
            mock.patch.object(game, "game_processes", side_effect=[[], dx11, dx11] + [[]] * 5),
            mock.patch.object(game.os, "startfile", create=True) as startfile,
            mock.patch.object(self.game.tuner, "connect"),
            mock.patch.object(self.game, "menu_ready", return_value=True),
            mock.patch.object(self.game, "quit"),
            mock.patch.object(game, "time", FakeClock()),
        ):
            with game.session(self.game, 1):
                pass
        startfile.assert_called_once_with(game.GAME_URL)
        self.assertEqual(files.copies_folders(), [])

    def test_a_refused_directx_9_game_is_closed_and_every_file_put_back(self):
        config = CONFIG_INI + b"LoggingEnabled = 1\r\n"
        write_files(self.user, {files.CONFIG: config})
        dx9 = ["civilizationv.exe"]
        with (
            mock.patch.object(game, "game_processes", side_effect=[[], dx9, dx9, []]),
            mock.patch.object(game.os, "startfile", create=True),
            mock.patch.object(self.game.tuner, "connect"),
            mock.patch.object(self.game, "menu_ready", return_value=True),
            mock.patch.object(self.game, "quit") as quit,
            mock.patch.object(game, "time", FakeClock()),
        ):
            with self.assertRaisesRegex(CheckError, "not the DirectX 11 version"):
                with game.session(self.game, 1):
                    pass
        quit.assert_called_once_with(60)
        self.assertEqual(read_files(self.user)[files.CONFIG], config)
        self.assertEqual(files.copies_folders(), [])


class SaveTest(UserFolderTest):
    def save(self, writes):
        """Save as the game would: writes says whether it writes the file anew."""
        rel = os.path.join(files.SAVES, "Check.Civ5Save")
        write_files(self.user, {rel: b"an older save of the same name"})
        os.utime(self.path(rel), (1, 1))

        def lua(state, code, timeout=30):
            if writes:
                write_files(self.user, {rel: b"this save"})
            return []

        with mock.patch.object(self.game, "lua", side_effect=lua), mock.patch.object(game, "time", FakeClock()):
            return self.game.save("Check")

    def test_a_save_counts_once_the_game_has_written_it_anew(self):
        self.assertEqual(self.save(writes=True), self.path(files.SAVES, "Check.Civ5Save"))

    def test_an_older_save_of_the_same_name_does_not_count(self):
        with self.assertRaisesRegex(CheckError, "the save Check did not happen"):
            self.save(writes=False)


class LoadScreenTest(UserFolderTest):
    def test_only_a_loading_screen_newer_than_the_last_games_is_pressed(self):
        g = game.Game(say=lambda text: None, user=self.user)
        polls = iter([[50], [50], [50], [50, 180], [50, 180]])
        listed = {game.LOAD_SCREEN: lambda: next(polls), game.IN_GAME: lambda: [174]}
        pressed = []

        def lua(state, code, timeout=30):
            if code == "OnActivateButtonClicked()":
                pressed.append(listed[game.LOAD_SCREEN]())
                listed[game.IN_GAME] = lambda: [174, 304]
            return []

        with (
            mock.patch.object(g, "state_ids", side_effect=lambda name: listed[name]()),
            mock.patch.object(g, "flag", return_value=False),
            mock.patch.object(g, "lua", side_effect=lua),
            mock.patch.object(game, "time", FakeClock()),
        ):
            g._through_load_screen(game.IN_GAME, "load", 60)
        self.assertEqual(pressed, [[50, 180]])

    def test_a_save_the_game_does_not_list_stops_at_once(self):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(g, "state_ids", return_value=[]),
            mock.patch.object(g, "lua", return_value=[game.REFUSED + "the game does not list the save x"]),
        ):
            with self.assertRaisesRegex(CheckError, "does not list the save"):
                g._through_load_screen(game.FRONT_END, "load", 60)


class EndTurnTest(UserFolderTest):
    def test_end_turn_is_sent_until_the_next_turn_starts(self):
        g = game.Game(say=lambda text: None, user=self.user)
        answers = iter([["false"], ["false"], ["true"]])
        sent = []

        def lua(state, code, timeout=30):
            if "CONTROL_ENDTURN" in code:
                sent.append(code)
                return next(answers)
            return []

        with (
            mock.patch.object(g, "turn", return_value=4),
            mock.patch.object(g, "blocker", return_value=(game.NOT_BLOCKED, "NO_ENDTURN_BLOCKING_TYPE")),
            mock.patch.object(g, "lua", side_effect=lua),
            mock.patch.object(g, "close_popups") as close_popups,
            mock.patch.object(game, "time", FakeClock()),
        ):
            self.assertEqual(g.end_turn(), 5)
        self.assertEqual(len(sent), 3)
        self.assertEqual(close_popups.call_count, 2)

    def test_a_pop_up_that_holds_the_turn_before_it_can_end_is_closed(self):
        g = game.Game(say=lambda text: None, user=self.user)
        blockers = iter([(3, "ENDTURN_BLOCKING_UNITS"), (game.NOT_BLOCKED, "NO_ENDTURN_BLOCKING_TYPE")])

        def lua(state, code, timeout=30):
            return ["true"] if "CONTROL_ENDTURN" in code else []

        with (
            mock.patch.object(g, "turn", return_value=4),
            mock.patch.object(g, "blocker", side_effect=lambda: next(blockers)),
            mock.patch.object(g, "lua", side_effect=lua),
            mock.patch.object(g, "close_popups") as close_popups,
            mock.patch.object(game, "time", FakeClock()),
        ):
            self.assertEqual(g.end_turn(), 5)
        self.assertEqual(close_popups.call_count, 1)

    def test_the_game_s_pop_ups_are_closed_but_bazaar_s_is_left(self):
        said = []
        g = game.Game(say=said.append, user=self.user)
        states = [
            (5, "CityStateGreetingPopup"),
            (6, STOPPED),
            (7, "TechPopup"),
            (8, "CityStateGreetingPopup"),
        ]
        asked = []

        def lua(state, code, timeout=30):
            asked.append(state)
            return ["closed"] if state == "CityStateGreetingPopup" else []

        with mock.patch.object(g.tuner, "states", return_value=states), mock.patch.object(g, "lua", side_effect=lua):
            self.assertEqual(g.close_popups(), ["CityStateGreetingPopup"])
        self.assertEqual(asked, ["CityStateGreetingPopup", "TechPopup"])
        self.assertEqual(said, ["closed CityStateGreetingPopup"])

    def test_bazaar_s_pop_up_is_not_one_the_checks_close(self):
        self.assertFalse(STOPPED.endswith("Popup"))

    def test_a_pop_up_that_will_not_close_does_not_keep_the_others_open(self):
        g = game.Game(say=lambda text: None, user=self.user)

        def lua(state, code, timeout=30):
            if state == "AdvisorPopup":
                raise tuner.LuaError("attempt to index a nil value")
            return ["closed"]

        states = [(5, "AdvisorPopup"), (6, "TechPopup")]
        with mock.patch.object(g.tuner, "states", return_value=states), mock.patch.object(g, "lua", side_effect=lua):
            self.assertEqual(g.close_popups(), ["TechPopup"])

    def test_a_game_that_closes_while_a_turn_ends_is_not_reported_as_a_stuck_turn(self):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(g, "turn", return_value=4),
            mock.patch.object(g, "lua", return_value=[]),
            mock.patch.object(g, "wait", side_effect=game.GameClosed("Civilization V closed while waiting")),
            mock.patch.object(g, "blocker") as blocker,
        ):
            with self.assertRaisesRegex(game.GameClosed, "^Civilization V closed while waiting$"):
                g.end_turn()
        blocker.assert_not_called()

    def end_turn_failing(self, blocker):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(g, "turn", return_value=4),
            mock.patch.object(g, "blocker", return_value=blocker),
            mock.patch.object(g, "lua", return_value=["false"]),
            mock.patch.object(g.tuner, "states", return_value=[]),
            mock.patch.object(game, "time", FakeClock()),
        ):
            g.end_turn()

    def test_a_turn_that_cannot_end_names_what_the_game_waits_for(self):
        with self.assertRaisesRegex(CheckError, "waiting for ENDTURN_BLOCKING_UNITS"):
            self.end_turn_failing((3, "ENDTURN_BLOCKING_UNITS"))

    def test_a_turn_that_ends_but_never_comes_back_says_nothing_blocked_it(self):
        with self.assertRaisesRegex(CheckError, "nothing blocks the turn"):
            self.end_turn_failing((game.NOT_BLOCKED, "NO_ENDTURN_BLOCKING_TYPE"))


class WaitTest(UserFolderTest):
    def test_a_missing_state_is_not_yet_and_the_last_error_is_named(self):
        g = game.Game(say=lambda text: None, user=self.user)

        def ready():
            raise tuner.NoSuchState("the game has no Lua state named InGame")

        with mock.patch.object(g.tuner, "connect") as connect, mock.patch.object(game, "time", FakeClock()):
            with self.assertRaisesRegex(CheckError, "no Lua state named InGame"):
                g.wait("the game starting", ready, 60)
        connect.assert_not_called()

    def test_a_dropped_connection_is_made_again_while_the_game_runs(self):
        g = game.Game(say=lambda text: None, user=self.user)
        answers = iter([tuner.TunerError("the game closed the tuner connection"), True])

        def ready():
            answer = next(answers)
            if isinstance(answer, Exception):
                raise answer
            return answer

        with (
            mock.patch.object(g.tuner, "connect") as connect,
            mock.patch.object(game, "game_processes", return_value=DX11),
            mock.patch.object(game, "time", FakeClock()),
        ):
            g.wait("the game loading", ready, 60)
        connect.assert_called_once()

    def test_the_game_is_left_to_the_player_until_two_looks_find_it_closed(self):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(game, "game_processes", side_effect=[DX11, [], DX11, [], []]) as processes,
            mock.patch.object(g.tuner, "close") as close,
            mock.patch.object(g.files, "beat") as beat,
            mock.patch.object(game, "time", FakeClock()),
        ):
            g.wait_until_closed()
        close.assert_called_once()
        self.assertEqual((processes.call_count, beat.call_count), (5, 5))
        self.assertTrue(g.handed_over)

    def test_a_first_ctrl_c_says_how_to_finish_and_a_second_leaves_the_game_open(self):
        said = []
        g = game.Game(say=said.append, user=self.user)
        clock = FakeClock()
        clock.sleep = mock.Mock(side_effect=[KeyboardInterrupt, None, KeyboardInterrupt])
        with (
            mock.patch.object(game, "game_processes", return_value=DX11),
            mock.patch.object(g.tuner, "close"),
            mock.patch.object(game, "time", clock),
        ):
            with self.assertRaises(KeyboardInterrupt):
                g.wait_until_closed()
        self.assertEqual(len(said), 1)
        self.assertTrue(said[0].startswith("Close Civilization V to finish"))

    def run_hand_over(self, processes=DX11, sleeping=None, presses=(False,), connect_error=None):
        self.said, self.clock = [], FakeClock()
        g = self.g = game.Game(say=self.said.append, user=self.user)
        g.files.running = tempfile.mkdtemp(prefix=files.COPIES_PREFIX)
        pause, presses = self.clock.sleep, list(presses)

        def sleep(seconds):
            pause(seconds)
            if sleeping:
                sleeping()

        def enter_pressed():
            return presses.pop(0) if len(presses) > 1 else presses[0]

        self.clock.sleep = sleep
        with (
            mock.patch.object(game, "game_processes", return_value=processes) as self.processes,
            mock.patch.object(game, "enter_pressed", enter_pressed),
            mock.patch.object(g.tuner, "connect", side_effect=connect_error) as self.connect,
            mock.patch.object(g.tuner, "close") as self.close,
            mock.patch.object(game, "time", self.clock),
        ):
            g.hand_over("Ask Claude to test over MCP.")
        return g

    def hand_back_after_a_minute(self):
        if self.clock.now >= 1060:
            open(os.path.join(self.g.files.running, files.HAND_BACK), "wb").close()

    def test_a_game_handed_over_lets_the_tuner_go_until_handed_back_then_connects_again(self):
        g = self.run_hand_over(sleeping=self.hand_back_after_a_minute)
        self.assertGreaterEqual(self.clock.now, 1060)
        self.assertFalse(g.handed_over)
        self.close.assert_called_once_with()
        self.connect.assert_called_once_with(10)
        self.assertEqual(self.said, ["Ask Claude to test over MCP.", game.hand_back_how(), "took the game back"])
        self.assertEqual(os.listdir(g.files.running), [])

    def test_enter_hands_the_game_back(self):
        g = self.run_hand_over(presses=[False, False, True])
        self.assertFalse(g.handed_over)
        self.connect.assert_called_once_with(10)

    def test_a_game_slow_to_answer_after_its_hand_back_is_given_longer(self):
        g = self.run_hand_over(presses=[False, True], connect_error=[tuner.TunerError("no answer"), None])
        self.assertEqual(self.connect.call_args_list, [mock.call(10), mock.call(60)])
        self.assertFalse(g.handed_over)
        self.assertEqual(self.said[-1], "took the game back")

    def test_an_enter_typed_before_the_hand_over_does_not_hand_it_back(self):
        self.run_hand_over(sleeping=self.hand_back_after_a_minute, presses=[True, False])
        self.assertGreaterEqual(self.clock.now, 1060)

    def test_a_game_closed_during_a_hand_over_ends_the_wait_and_is_left_closed(self):
        with self.assertRaisesRegex(game.GameClosed, "closed during the hand-over"):
            self.run_hand_over(processes=[])
        self.connect.assert_not_called()
        self.assertNotIn("took the game back", self.said)
        self.assertTrue(self.g.handed_over)
        self.assertEqual(os.listdir(self.g.files.running), [])

    def test_a_game_closed_just_before_its_hand_back_counts_as_closed_during_the_hand_over(self):
        def closed_then_handed_back():
            self.processes.return_value = []
            open(os.path.join(self.g.files.running, files.HAND_BACK), "wb").close()

        with self.assertRaisesRegex(game.GameClosed, "closed during the hand-over"):
            self.run_hand_over(sleeping=closed_then_handed_back, connect_error=tuner.TunerError("no answer"))
        self.assertNotIn("took the game back", self.said)

    def test_the_hand_back_line_names_this_python_and_offers_enter_only_in_a_console_window(self):
        command = 'run "%s" -m bazaar_check --hand-back in the folder that holds bazaar_check' % sys.executable
        ends = "Closing the game instead ends the run."
        with mock.patch.object(game, "has_console", return_value=True):
            self.assertEqual(
                game.hand_back_how(),
                "When you are done, hand the game back: press Enter here, or %s. %s" % (command, ends),
            )
        with mock.patch.object(game, "has_console", return_value=False):
            self.assertEqual(game.hand_back_how(), "When you are done, hand the game back: %s. %s" % (command, ends))

    def test_a_first_ctrl_c_during_a_hand_over_says_how_to_finish_and_a_second_stops(self):
        pauses = []

        def ctrl_c_at_the_first_and_third_pause():
            pauses.append(1)
            if len(pauses) in (1, 3):
                raise KeyboardInterrupt

        with self.assertRaises(KeyboardInterrupt):
            self.run_hand_over(sleeping=ctrl_c_at_the_first_and_third_pause)
        self.assertEqual(len(self.said), 3)
        self.assertEqual(self.said[2], "Hand the game back to finish the run. " + game.LEFT_OPEN)
        self.assertEqual(os.listdir(self.g.files.running), [])

    def test_enter_counts_only_in_a_console_window(self):
        keys = iter(["a", "\r", "x"])
        with (
            mock.patch.object(game, "has_console", return_value=True) as has_console,
            mock.patch.object(game.msvcrt, "kbhit", side_effect=[True, True, True, False, False]),
            mock.patch.object(game.msvcrt, "getwch", side_effect=lambda: next(keys, "b")),
        ):
            self.assertTrue(game.enter_pressed())
            self.assertFalse(game.enter_pressed())
            has_console.return_value = False
            self.assertFalse(game.enter_pressed())

    def test_input_from_nul_or_a_pipe_is_no_console_window_though_nul_passes_isatty(self):
        read_end, write_end = os.pipe()
        with open(os.devnull) as nul, os.fdopen(read_end) as pipe:
            os.close(write_end)
            self.assertTrue(nul.isatty())
            for stdin in (nul, pipe, None):
                with self.subTest(stdin=stdin), mock.patch.object(game.sys, "stdin", stdin):
                    self.assertFalse(game.has_console())

    def test_quitting_connects_again_when_the_port_was_let_go(self):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(game, "game_processes", side_effect=[DX11, []]),
            mock.patch.object(g.tuner, "connect") as connect,
            mock.patch.object(g, "live_state", return_value=game.FRONT_END),
            mock.patch.object(g, "lua") as lua,
            mock.patch.object(game, "time", FakeClock()),
        ):
            g.quit()
        connect.assert_called_once_with(10)
        lua.assert_called_once_with(game.FRONT_END, "UI.ExitGame()", timeout=10)

    def test_quitting_uses_the_connection_it_has(self):
        g = game.Game(say=lambda text: None, user=self.user)
        with (
            mock.patch.object(type(g.tuner), "connected", new_callable=mock.PropertyMock, return_value=True),
            mock.patch.object(g.tuner, "connect") as connect,
            mock.patch.object(g, "live_state", return_value=game.IN_GAME),
            mock.patch.object(g, "lua") as lua,
            mock.patch.object(game, "time", FakeClock()),
        ):
            g.quit()
        connect.assert_not_called()
        lua.assert_called_once_with(game.IN_GAME, "UI.ExitGame()", timeout=10)

    def test_a_game_that_closed_ends_the_wait_at_once(self):
        g = game.Game(say=lambda text: None, user=self.user)

        def ready():
            raise tuner.TunerError("the game closed the tuner connection")

        with self.assertRaisesRegex(game.GameClosed, "closed while waiting"):
            g.wait("the game starting", ready, 60)


if __name__ == "__main__":
    unittest.main()
