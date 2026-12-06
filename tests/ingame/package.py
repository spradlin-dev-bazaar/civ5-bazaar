"""Build the in-game toy plugins and lay out mod folders for the host, VMC's database files, each toy and a check of
VMC's events.

With "bench plain" or "bench host", lay out the benchmark mod instead, holding the build made by
build-dll.cmd bench or build-hooked.cmd bench. Both share one mod id, so a save made with either
loads with either. Output goes to tests/ingame/out/MODS. run.py puts the test mods into the game's
MODS folder for its checks; copy the benchmark mod there by hand.
"""

import collections
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "generator"))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))

import common  # noqa: E402
import mods  # noqa: E402
from bazaar_check import files  # noqa: E402

PROJECT = common.engine_project()
HOST_OUT = common.HOST_OUTPUT
OUT = os.path.join(HERE, "out")
MODS = os.path.join(OUT, "MODS")
CL = r"C:\Program Files (x86)\Microsoft Visual Studio 9.0\VC\bin\cl.exe"

PLAIN_OUT = os.path.join(common.SOURCE_ROOT, "BuildOutput", "VS2008_ModWin32")

BENCH_ID = "d9b32c9d-2f72-42f0-b53e-50b86d1ed3c7"
EARLIER_BAZAAR_NAME = "Earlier Bazaar Stand-in"
EARLIER_BAZAAR_ID = next(iter(common.BAZAAR_VERSIONS.values())).mod_id
BENCH_DLLS = {
    "plain": os.path.join(PLAIN_OUT, "CvGameCoreDLL_Expansion2Win32Mod.dll"),
    "host": common.HOST_DLL,
}
Toy = collections.namedtuple("Toy", "define dll_name mod_name mod_id")
TOYS = [
    Toy("GOLD", "ToyGold", "Toy Gold Plugin", "c411a905-2f0d-471c-848b-357ccf98ab4b"),
    Toy("RIVAL", "ToyRival", "Toy Rival Plugin", "bd4f6967-e129-4de5-9ac5-58627909ed43"),
    Toy("CRASH", "ToyCrash", "Toy Crash Plugin", "6172647d-3bcb-41fa-9cde-870a7723518f"),
    Toy("NEWER", "ToyNewer", "Toy Newer Plugin", "1e11469a-724f-42b1-9d52-2ca0ca704665"),
    Toy("HAND", "ToyHand", "Toy Hand Plugin", "d6d32c6a-5f13-49b5-ab37-505f39e88adc"),
    Toy("HAND_REPLACE", "ToyHandReplace", "Toy Hand Replace Plugin", "2df335dd-943f-40dd-86a9-241903d92043"),
    Toy("SAVES", "ToySaves", "Toy Saves Plugin", "b012c631-4178-4d68-99af-7c2fcf5d3701"),
    Toy("DEPENDS", "ToyDepends", "Toy Depends Plugin", "197949e3-a1f1-4cf1-9c2a-bb134f6af024"),
    Toy("CONFLICTS", "ToyConflicts", "Toy Conflicts Plugin", "9add2a1b-6d2e-4463-919a-4e13343b6bad"),
    Toy("SETTINGS", "ToySettings", "Toy Settings Plugin", "9cfcbcbc-e85c-4f95-8472-7dea9e086581"),
    Toy("DECLINE", "ToyDecline", "Toy Decline Plugin", "15ebfbf4-970c-4419-ab95-fd24d810f777"),
    Toy("MANY_SETTINGS", "ToyManySettings", "Toy Many Settings Plugin", "abac42ef-d427-46f4-81c8-b415be31ddd5"),
]
VMC_CHECK_ID = "a78808bb-cf9a-4543-9953-bc7b1ea3bed0"
# Runs after VMC's CustomModOptions.xml has added the row only if the game orders it after VMC's files, because like
# mods made for VMC it only references VMC's mod id.
VMC_CHECK_SQL = "UPDATE CustomModOptions SET Value = 1 WHERE Name = 'EVENTS_PLAYER_TURN';\n"
VMC_CHECK_LUA = """print("DLL id " .. Game.GetDllGuid())
print("EVENTS_PLAYER_TURN on: " .. tostring(Game.IsCustomModOption("EVENTS_PLAYER_TURN")))
GameEvents.PlayerDoneTurn.Add(function(iPlayer) print("PlayerDoneTurn for player " .. iPlayer) end)
print("Game.ToyHandPing: " .. (Game.ToyHandPing and Game.ToyHandPing() or "missing"))
print("Game.ToyHandRaise: " .. (Game.ToyHandRaise and tostring(select(2, pcall(Game.ToyHandRaise))) or "missing"))
"""
VMC_CHECK_XML = '<?xml version="1.0" encoding="utf-8"?>\n<Context>\n</Context>\n'


def build_problem(dll, want_bench):
    """Why this DLL is the wrong build to package, or None. Benchmark builds start autoplay by themselves."""
    if not os.path.exists(dll):
        return "%s does not exist; build it first." % dll
    with open(dll, "rb") as f:
        bench = b"CivTurnBench.csv" in f.read()
    if bench and not want_bench:
        return "%s is a benchmark build; rebuild it without the bench option." % dll
    if want_bench and not bench:
        return "%s is not a benchmark build; rebuild it with the bench option." % dll
    return None


def write_toy_mod(dll_name, mod_name, mod_id):
    folder = mods.new_mod_folder(MODS, mod_name)
    dll = dll_name + ".dll"
    shutil.copyfile(os.path.join(OUT, "build", dll), os.path.join(folder, dll))
    mods.write_modinfo(
        folder,
        mod_name,
        mod_id,
        "Test plugin for the %s." % mods.HOST_NAME,
        [(dll, 0)],
        [],
        dependencies=[(mods.HOST_ID, mods.HOST_NAME)],
        affects_saves=True,
    )


def write_vmc_check_mod():
    name = "Toy VMC Check"
    folder = mods.new_mod_folder(MODS, name)
    parts = [("VmcCheck.sql", VMC_CHECK_SQL, 0), ("VmcCheck.lua", VMC_CHECK_LUA, 1), ("VmcCheck.xml", VMC_CHECK_XML, 1)]
    for file_name, content, _ in parts:
        with open(os.path.join(folder, file_name), "w") as f:
            f.write(content)
    teaser = "Test mod for the %s: switches on one VMC event and writes it to Lua.log." % mods.HOST_NAME
    mods.write_modinfo(
        folder,
        name,
        VMC_CHECK_ID,
        teaser,
        [(file_name, vfs) for file_name, _, vfs in parts],
        ["VmcCheck.sql"],
        [("InGameUIAddin", "VmcCheck.xml", "VMC check", teaser)],
        references=[(mods.VMC_MOD_ID, "DLL - Various Mod Components")],
    )


def write_earlier_bazaar_mod():
    """An empty mod with the oldest version's mod ID, which every later version's Bazaar blocks."""
    folder = mods.new_mod_folder(MODS, EARLIER_BAZAAR_NAME)
    teaser = "Stand-in for an earlier version's Bazaar, which the %s blocks." % mods.HOST_NAME
    mods.write_modinfo(folder, EARLIER_BAZAAR_NAME, EARLIER_BAZAAR_ID, teaser, [], [])


def write_bench_mod(build):
    teaser = "Benchmark build (%s): the computer plays by itself and logs how long each turn takes." % build
    mods.write_dll_mod(MODS, "Civ Bench", BENCH_ID, teaser, BENCH_DLLS[build])
    print("mod folder in", MODS)
    return 0


def main(args):
    if args not in ([], ["bench", "plain"], ["bench", "host"]):
        print("usage: package.py [bench plain|bench host]")
        return 1
    bench = bool(args)
    dll = BENCH_DLLS[args[1]] if bench else common.HOST_DLL
    problem = build_problem(dll, bench)
    if problem:
        print(problem)
        return 1
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    if bench:
        return write_bench_mod(args[1])
    build = os.path.join(OUT, "build")
    os.makedirs(build)
    env = common.vs_env()
    flags = [
        CL,
        "/nologo",
        "/O2",
        "/Oy",
        "/Ob2",
        "/GS-",
        "/MD",
        "/EHsc",
        "/W3",
        "/fp:strict",
        "/LD",
        "/wd4251",
        "/wd4275",
        "/I" + PROJECT.mirror_dir,
        "/I" + common.HOST_DIR,
        "/I" + os.path.join(PROJECT.build_dir, "sdk"),
    ]
    flags += ["/D" + d for d in common.PLUGIN_DEFINES]
    flags += ["/I" + os.path.join(common.SOURCE_ROOT, inc) for inc in common.SUPPORT_INCLUDE]
    libs = [os.path.join(HOST_OUT, "CvGameCore_Expansion2.lib")]
    libs += [os.path.join(common.SOURCE_ROOT, lib) for lib in common.SUPPORT_LIBS]
    for toy in TOYS:
        cmd = flags + [
            "/DTOY_" + toy.define,
            "/Fo" + os.path.join(build, toy.dll_name + ".obj"),
            "/Fe" + os.path.join(build, toy.dll_name + ".dll"),
            os.path.join(HERE, "toy_ingame.cpp"),
        ]
        cmd += libs + ["/link", "/NODEFAULTLIB:libcmt"]
        p = subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace")
        if p.returncode != 0:
            print(p.stdout[-4000:], p.stderr[-2000:])
            return 1
        print("built", toy.dll_name + ".dll")
    mods.write_host_mod(MODS, "Test build of the %s." % mods.HOST_NAME, common.HOST_DLL, version=files.TEST_VERSION)
    for toy in TOYS:
        write_toy_mod(toy.dll_name, toy.mod_name, toy.mod_id)
    write_vmc_check_mod()
    write_earlier_bazaar_mod()
    print("mod folders in", MODS)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
