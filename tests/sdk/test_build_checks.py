"""bazaar-build.ps1, the part of both templates' build.cmd that finds the project's files and the SDK and checks the
package, run on copies of the templates with fake_build.py standing in for the building in between; the plugin
template's build.cmd, run up to Visual C++; and the texts that name the Bazaar version the templates are for.

python -m unittest discover -s tests/sdk
"""

import contextlib
import filecmp
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import uuid
from xml.etree import ElementTree

import fake_build

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "generator"))
sys.path.insert(0, os.path.join(REPO, "tools"))
sys.path.insert(0, os.path.join(REPO, "sdk"))

import build_sdk  # noqa: E402
import common  # noqa: E402
import version  # noqa: E402

PLUGIN_TEMPLATE = os.path.join(REPO, "sdk", "plugin-template")
LUA_TEMPLATE = os.path.join(REPO, "claude-plugin", "skills", "new-lua-mod", "template")
SKILLS = os.path.join(REPO, "claude-plugin", "skills")
NEW_DLL_PLUGIN = os.path.join(SKILLS, "new-dll-plugin", "scripts", "new-dll-plugin.ps1")
NEW_LUA_MOD = os.path.join(SKILLS, "new-lua-mod", "scripts", "new-lua-mod.ps1")
GUIDE = os.path.join(REPO, "sdk", "README.md")
SCRIPT = "bazaar-build.ps1"
# The files the guide's steps for a new Bazaar version copy from that version's SDK over the project's own.
COPIED_FILES = ("build.cmd", "check.cmd", "play.cmd", SCRIPT)
TEMPLATE_NAMES = ("TemplatePlugin", "Template Plugin", "TemplateLuaMod", "Template Lua Mod")
NAME = "Score Doubler"
DLL = "ScoreDoubler.dll"
PACKAGE = NAME + " (v 1).civ5mod"
MSBUILD = "{http://schemas.microsoft.com/developer/msbuild/2003}"
LIST_ENTRY = re.compile(r"^\s+'(\d+\.\d+)' = '([0-9a-f-]+)'$", re.M)
SAVES_OFF = "<AffectsSavedGames>0</AffectsSavedGames>"

ElementTree.register_namespace("", MSBUILD[1:-1])


def read(path):
    with open(path, encoding="latin-1", newline="") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="latin-1", newline="") as f:
        f.write(text)


def bazaar_version():
    return version.bazaar_version(version.read().release)


def other_version(of):
    major, minor = of.split(".")
    return "%s.%d" % (major, int(minor) + 1)


def sdk_variable(of):
    return "BAZAAR_SDK_" + of.replace(".", "_")


def known_versions(script):
    return dict(LIST_ENTRY.findall(read(script)))


def civ5proj(folder):
    (name,) = [n for n in os.listdir(os.path.join(folder, "mod")) if n.endswith(".civ5proj")]
    return os.path.join(folder, "mod", name)


def edit_project(folder, change):
    path = civ5proj(folder)
    tree = ElementTree.parse(path)
    change(tree.getroot().find(MSBUILD + "PropertyGroup"))
    tree.write(path, encoding="utf-8", xml_declaration=True)


def setting_values(**values):
    def change(group):
        for name, value in values.items():
            group.find(MSBUILD + name).text = value

    return change


def dependency_on(group, mod_id):
    (found,) = [a for a in group.iter(MSBUILD + "Association") if a.find(MSBUILD + "Id").text.lower() == mod_id]
    return found


def quoted(names):
    """The names in a line that start prints for build.cmd's for loops, each in quotes."""
    return re.findall(r'"([^"]+)"', names)


class BuildScriptTest(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        self.version = bazaar_version()
        self.variable = sdk_variable(self.version)
        self.sdk = self.make_sdk(os.path.join(self.root, "Bazaar SDK"), self.version)
        self.temp = os.path.join(self.root, "temp")
        os.makedirs(self.temp)
        self.env = dict((k, v) for k, v in os.environ.items() if not k.upper().startswith("BAZAAR_SDK"))
        self.env.update(TEMP=self.temp, TMP=self.temp)

    def make_sdk(self, folder, api, release=None):
        """An SDK for api, "major.minor", whose header has no release number unless release is given."""
        os.makedirs(os.path.join(folder, "include"), exist_ok=True)
        write(os.path.join(folder, "CivPlugin.vsprops"), "")
        major, minor = api.split(".")
        header = "#define CIV_HOST_API_MAJOR %s\n#define CIV_HOST_API_MINOR %s\n" % (major, minor)
        if release is not None:
            header += "#define CIV_HOST_API_RELEASE %d\n" % release
        write(os.path.join(folder, "include", "CivPluginApi.h"), header)
        return folder

    def project(self, template=PLUGIN_TEMPLATE, inside=None):
        """With the template's settings and DLL name changed, in a folder with a space in its name, so the script's
        quoting is tested."""
        folder = os.path.join(inside or self.root, NAME)
        shutil.copytree(template, folder, ignore=shutil.ignore_patterns("out", "Build", "Packages", "__pycache__"))
        teaser = "Doubles every player's score."
        edit_project(
            folder,
            setting_values(Guid=str(uuid.uuid4()), Name=NAME, Authors="Jane Doe", Teaser=teaser, Description=teaser),
        )
        vcproj = os.path.join(folder, "src", "TemplatePlugin.vcproj")
        if os.path.exists(vcproj):
            write(vcproj, read(vcproj).replace("TemplatePlugin.dll", DLL))
        return folder

    def run_script(self, folder, step, plugin=True, **env):
        done = subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(folder, SCRIPT), step]
            + (["-Plugin"] if plugin else []),
            env=dict(self.env, **env),
            capture_output=True,
            text=True,
            errors="replace",
        )
        self.assertEqual(
            [n for n in os.listdir(self.temp) if n.startswith("bazaar-build-")], [], "unpacked package left"
        )
        return done

    def start(self, folder, plugin=True, **env):
        done = self.run_script(folder, "start", plugin, **env)
        self.assertEqual(done.returncode, 0, done.stderr)
        return dict(line.split("=", 1) for line in done.stdout.splitlines())

    def check(self, folder, found, plugin=True):
        return self.run_script(folder, "check", plugin, **({"BAZAAR_SDK": found["SDK"]} if plugin else {}))

    def build(self, folder, plugin=True, **fake):
        """start, the fake build and check, as build.cmd runs them, with the SDK given to a plugin's build.cmd. The
        fake build packs the DLL start named, declaring the SDK's API version, unless fake says otherwise."""
        found = self.start(folder, plugin, **({"BAZAAR_SDK_GIVEN": self.sdk} if plugin else {}))
        fake.setdefault("dlls", quoted(found["DLLS"]) if plugin else [])
        fake.setdefault("api", self.version)
        fake_build.Build(**fake).pack(folder)
        return self.check(folder, found, plugin)

    def assert_checked(self, done, package=PACKAGE):
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("build: checked Packages\\" + package, done.stdout)

    def assert_problems(self, folder, done, *words):
        self.assertEqual(done.returncode, 1, done.stdout)
        self.assertIn("build: Packages\\%s has these problems:" % PACKAGE, done.stderr)
        for word in words:
            self.assertIn(word, done.stderr)
        self.assertIn(
            "build.cmd deleted the package, so that nobody can upload a broken package by mistake.", done.stderr
        )
        self.assertEqual(os.listdir(os.path.join(folder, "Packages")), [])

    def assert_start_stops(self, folder, words, plugin=True, **env):
        done = self.run_script(folder, "start", plugin, **env)
        self.assertEqual(done.returncode, 1, done.stdout)
        self.assertEqual(done.stdout, "")
        for word in words:
            self.assertIn(word, done.stderr)
        return done

    def assert_sdk(self, found, sdk=None):
        self.assertEqual(os.path.normcase(found["SDK"]), os.path.normcase(sdk or self.sdk))

    def test_the_sdk_given_to_build_cmd_is_used(self):
        other = self.make_sdk(os.path.join(self.root, "Other SDK"), self.version)
        self.assert_sdk(self.start(self.project(), BAZAAR_SDK_GIVEN=self.sdk, **{self.variable: other}))

    def test_without_one_the_variable_for_the_version_the_mod_depends_on_is_used(self):
        self.assert_sdk(self.start(self.project(), **{self.variable: self.sdk}))

    def test_without_either_the_folder_above_the_project_is_used(self):
        self.assert_sdk(self.start(self.project(inside=self.sdk)))

    def test_a_folder_given_with_a_separator_at_its_end_is_printed_without_it(self):
        folder = self.project()
        for end in ("\\", "/"):
            self.assert_sdk(self.start(folder, BAZAAR_SDK_GIVEN=self.sdk + end))
            self.assert_sdk(self.start(folder, **{self.variable: self.sdk + end}))

    def test_without_any_sdk_it_names_the_variable_and_the_one_visual_cpp_reads(self):
        folder = self.project()
        done = self.assert_start_stops(folder, ["No Bazaar SDK was found for Bazaar " + self.version, self.variable])
        self.assertNotIn("Visual C++ reads", done.stderr)
        self.assert_start_stops(
            folder, ["is the variable that Visual C++ reads. build.cmd reads " + self.variable], BAZAAR_SDK=self.sdk
        )

    def test_an_sdk_whose_header_names_no_api_version_is_refused(self):
        folder = self.project()
        sdk = self.make_sdk(os.path.join(self.root, "Odd SDK"), self.version)
        write(os.path.join(sdk, "include", "CivPluginApi.h"), "// no version here\n")
        self.assert_start_stops(folder, ["include\\CivPluginApi.h", "names no API version"], BAZAAR_SDK_GIVEN=sdk)

    def test_a_folder_that_is_not_an_sdk_is_refused(self):
        folder = self.project()
        half = os.path.join(self.root, "Half SDK")
        os.makedirs(half)
        write(os.path.join(half, "CivPlugin.vsprops"), "")
        self.assert_start_stops(folder, ["given to build.cmd", "is not a Bazaar SDK"], BAZAAR_SDK_GIVEN=half)
        self.assert_start_stops(
            folder, ["The folder in " + self.variable, "is not a Bazaar SDK"], **{self.variable: half}
        )

    def test_an_sdk_for_another_bazaar_version_is_refused(self):
        other = other_version(self.version)
        newer = self.make_sdk(os.path.join(self.root, "Newer SDK"), other)
        self.assert_start_stops(
            self.project(), ["is for Bazaar " + other, "depends on Bazaar " + self.version], BAZAAR_SDK_GIVEN=newer
        )

    def test_a_mod_that_depends_on_no_bazaar_the_script_knows_is_refused(self):
        folder = self.project()
        bazaar = known_versions(os.path.join(folder, SCRIPT))[self.version]

        def depend_on_another_mod(group):
            dependency_on(group, bazaar).find(MSBUILD + "Id").text = str(uuid.uuid4())

        edit_project(folder, depend_on_another_mod)
        words = ["does not depend on a Bazaar version that this build script can build for"]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)

    def test_a_mod_that_depends_on_two_bazaar_versions_is_refused(self):
        folder = self.project()
        script = os.path.join(folder, SCRIPT)
        bazaar = known_versions(script)[self.version]
        second = str(uuid.uuid4())
        entry = "    '%s' = '%s'\n" % (self.version, bazaar)
        write(script, read(script).replace(entry, entry + "    '9.9' = '%s'\n" % second))

        def depend_on_both(group):
            dependency = dependency_on(group, bazaar)
            copy = ElementTree.fromstring(ElementTree.tostring(dependency))
            copy.find(MSBUILD + "Id").text = second
            group.find(MSBUILD + "ModDependencies").append(copy)

        edit_project(folder, depend_on_both)
        words = ["depends on Bazaar", "9.9", "built for a single Bazaar version"]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)

    def test_start_prints_the_files_build_cmd_builds_from_and_a_lua_mod_needs_no_sdk(self):
        found = self.start(self.project(), BAZAAR_SDK_GIVEN=self.sdk)
        self.assert_sdk(found)
        expected = {
            "VCPROJS": '"src\\TemplatePlugin.vcproj"',
            "DLLS": '"%s"' % DLL,
            "NAME": NAME,
            "PROJECT": "mod\\TemplatePlugin.civ5proj",
        }
        self.assertEqual(list(found), ["SDK"] + list(expected), "PROJECT last, as build.cmd expects")
        self.assertEqual(dict(found, SDK=None), dict(expected, SDK=None))
        shutil.rmtree(os.path.join(self.root, NAME))
        lua = self.run_script(self.project(LUA_TEMPLATE), "start", False)
        self.assertEqual((lua.returncode, lua.stderr), (0, ""))
        self.assertEqual(lua.stdout.splitlines(), ["NAME=" + NAME, "PROJECT=mod\\TemplateLuaMod.civ5proj"])

    def test_a_plugin_needs_a_vcproj_that_names_its_dll(self):
        folder = self.project()
        vcproj = os.path.join(folder, "src", "TemplatePlugin.vcproj")
        text = read(vcproj)
        for output in ("$(OutDir)\\$(ProjectName).dll", "..\\bin\\" + DLL):
            write(vcproj, text.replace("$(OutDir)\\" + DLL, output))
            self.assert_start_stops(folder, ["does not give the file name of the DLL"], BAZAAR_SDK_GIVEN=self.sdk)
        write(vcproj, text.replace('OutputDirectory="$(ProjectDir)out"', 'OutputDirectory="$(SolutionDir)Release"'))
        words = ["does not set the Output Directory", "to $(ProjectDir)out"]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)
        write(vcproj, text.replace("</Files>", ""))
        self.assert_start_stops(
            folder,
            ["src\\", "is not valid XML", "Open the file in a text editor and fix the XML."],
            BAZAAR_SDK_GIVEN=self.sdk,
        )
        os.remove(vcproj)
        words = ["Found no .vcproj file in the src folder."]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)

    def test_start_removes_a_package_an_earlier_build_left(self):
        for template, plugin in ((PLUGIN_TEMPLATE, True), (LUA_TEMPLATE, False)):
            folder = self.project(template)
            os.makedirs(os.path.join(folder, "Packages"))
            left = os.path.join(folder, "Packages", "Old Name (v 1).civ5mod")
            kept = os.path.join(folder, "Packages", NAME + " (v 2).civ5mod")
            for path in (left, kept):
                write(path, "")
            self.start(folder, plugin, BAZAAR_SDK_GIVEN=self.sdk)
            self.assertEqual(os.listdir(os.path.join(folder, "Packages")), [os.path.basename(kept)])
            shutil.rmtree(folder)

    def test_a_project_the_script_cannot_read_stops_it(self):
        folder = self.project(LUA_TEMPLATE)
        path = civ5proj(folder)
        text = read(path)
        edit_project(folder, setting_values(ModVersion="first"))
        self.assert_start_stops(folder, ["has no <ModVersion> line with a whole number"], False)
        write(path, text)
        edit_project(folder, setting_values(Name=" "))
        self.assert_start_stops(folder, ["No mod name was found in mod\\TemplateLuaMod.civ5proj."], False)
        write(path, text.replace("</Name>", "", 1))
        self.assert_start_stops(
            folder, ["mod\\", "is not valid XML", "Open the file in a text editor and fix the XML."], False
        )
        write(path, text)
        shutil.copy(path, path.replace(".civ5proj", " copy.civ5proj"))
        self.assert_start_stops(folder, ["Expected exactly one .civ5proj file in the mod folder, but found 2."], False)

    def test_a_project_saved_with_a_byte_order_mark_is_read(self):
        folder = self.project()
        write(civ5proj(folder), "\xef\xbb\xbf" + read(civ5proj(folder)))
        self.assert_checked(self.build(folder))

    def test_a_plugin_and_a_lua_mod_that_are_right_pass_without_warnings(self):
        for template, plugin in ((PLUGIN_TEMPLATE, True), (LUA_TEMPLATE, False)):
            folder = self.project(template)
            done = self.build(folder, plugin)
            self.assert_checked(done)
            self.assertNotIn("warning", done.stdout)
            shutil.rmtree(folder)

    def test_mods_made_with_the_scaffold_scripts_build_without_warnings(self):
        shutil.copytree(
            PLUGIN_TEMPLATE,
            os.path.join(self.sdk, "plugin-template"),
            ignore=shutil.ignore_patterns("out", "Build", "Packages", "__pycache__"),
        )
        made = os.path.join(self.root, "made")
        os.makedirs(made)
        for script, options, plugin in (
            (NEW_DLL_PLUGIN, ["-Sdk", self.sdk], True),
            (NEW_LUA_MOD, ["-Options", "none"], False),
        ):
            scaffold = ["powershell", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", script]
            scaffold += ["-DisplayName", NAME, "-Author", "Jane Doe", "-Destination", made] + options
            done = subprocess.run(scaffold, env=self.env, capture_output=True, text=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            folder = os.path.join(made, "ScoreDoubler")
            built = self.build(folder, plugin)
            self.assert_checked(built)
            self.assertNotIn("warning", built.stdout)
            shutil.rmtree(folder)

    def test_what_is_left_of_either_template_is_a_warning_and_the_build_still_passes(self):
        for template, plugin in ((PLUGIN_TEMPLATE, True), (LUA_TEMPLATE, False)):
            folder = os.path.join(self.root, "Unchanged")
            shutil.copytree(template, folder, ignore=shutil.ignore_patterns("out", "Build", "Packages", "__pycache__"))
            done = self.build(folder, plugin)
            self.assertEqual(done.returncode, 0, done.stderr)
            warnings = [line for line in done.stdout.splitlines() if line.startswith("build: warning: ")]
            expected = ["template's mod ID", "the template's name", "'Your name'", "the template's text"]
            self.assertEqual(len(warnings), len(expected), done.stdout)
            for words in expected:
                self.assertTrue(any(words in line for line in warnings), words)
            shutil.rmtree(folder)

    def test_a_mod_that_changes_the_database_must_affect_saved_games(self):
        folder = self.project()
        write(os.path.join(folder, "mod", "Data.sql"), "UPDATE Units SET Cost = 1;\n")
        for saves in (SAVES_OFF, "<!-- %s -->" % fake_build.SAVES):
            self.assert_problems(folder, self.build(folder, saves=saves), "changes the game's database but is not set")

    def test_a_mod_with_plugins_must_affect_saved_games(self):
        folder = self.project()
        self.assert_problems(
            folder, self.build(folder, saves=SAVES_OFF), "it holds plugins but is not set to affect saved games"
        )

    def test_a_plugin_mod_needs_a_dll_that_stores_the_version_of_the_plugin_api(self):
        folder = self.project()
        none = "none of its DLLs stores the version of the plugin API"
        self.assert_problems(folder, self.build(folder, api=None), none)
        lacking = self.build(folder, skip_dll=DLL)
        self.assert_problems(folder, lacking, "it lacks %s, which a project in src builds" % DLL)
        self.assertNotIn(
            none, lacking.stderr, "a missing DLL gets only the problem that says to add its <Content> entry"
        )

    def test_an_xml_database_update_must_be_valid_xml(self):
        folder = self.project()
        write(os.path.join(folder, "mod", "Rows.xml"), "<GameData>")
        self.assert_problems(folder, self.build(folder), "Rows.xml is not valid XML")

    def test_an_unlisted_plugin_dll_is_refused(self):
        folder = self.project()
        self.assert_problems(folder, self.build(folder, unlisted_dll=DLL), "does not list " + DLL)

    def test_a_plugin_dll_in_a_subfolder_passes_when_the_mod_lists_it_at_that_path(self):
        folder = self.project()
        self.assert_checked(self.build(folder, dll_folder="Bin"))
        for prefix in ("Bin/", ".\\Bin\\", "Bin\\\\"):
            with self.subTest(prefix=prefix):
                self.assert_checked(self.build(folder, dll_folder="Bin", listed_prefix=prefix))
        unlisted = "does not list Bin\\%s among the mod's files" % DLL
        self.assert_problems(folder, self.build(folder, dll_folder="Bin", listed_prefix=""), unlisted)
        self.assert_problems(folder, self.build(folder, dll_folder="Bin", bits=64), "32-bit Windows DLL")

    def test_two_copies_of_a_plugin_dll_are_refused_since_they_share_its_plugin_id(self):
        folder = self.project()
        words = "Old\\%s and %s have the same plugin ID" % (DLL, DLL)
        self.assert_problems(folder, self.build(folder, copy_in="Old"), words)

    def test_a_plugin_dll_must_declare_its_sdk_s_api_version_as_a_32_bit_dll(self):
        folder = self.project()
        other = other_version(self.version)
        self.assert_problems(folder, self.build(folder, api=other), "declares API " + other)
        self.assert_problems(folder, self.build(folder, bits=64), "32-bit Windows DLL")

    def test_a_plugin_dll_must_carry_a_description_that_bazaar_can_read(self):
        folder = self.project()
        no_description = "has no description. Add a CIV_PLUGIN_DESCRIPTION"
        self.assert_problems(folder, self.build(folder, description=None), no_description)
        for text, words in (
            ("name\tPlugin\nversion\t1\n", "gives no id"),
            ("id\tplugin\nname\t\nversion\t1\n", "gives its name empty or with an extra tab"),
            ("id\tplugin\nid\tother\nname\tPlugin\nversion\t1\n", "gives its id twice"),
            ("id\tplugin\nname\tMy\tPlugin\nversion\t1\n", "gives its name empty or with an extra tab"),
            ("ID\tplugin\nname\tPlugin\nversion\t1\n", "gives no id"),
            ("id\tplugin\nname\tMy\nPlugin\nversion\t1\n", "has a line with text but no tab"),
            (
                "id\tplugin\nname\tPlugin\nversion\t1\ndepends\t\t\n",
                "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
            ),
            (
                "id\tplugin\nname\tPlugin\nversion\t1\ndepends\t\tcore\textra\n",
                "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
            ),
            (
                "id\tplugin\nname\tPlugin\nversion\t1\nconflicts\tstacking\n",
                "gives a conflicts record that has no plugin ID, or that is missing a field or has an extra field",
            ),
            (
                "id\tplugin\nname\tPlugin\nversion\t1\nevent\tA\tB\n",
                "gives an event record that has no name, or that holds an extra tab",
            ),
            (
                "id\tplugin\nname\tPlugin\nversion\t1\nevent\t\n",
                "gives an event record that has no name, or that holds an extra tab",
            ),
        ):
            with self.subTest(text=text):
                problem = "the description in %s %s" % (DLL, words)
                self.assert_problems(folder, self.build(folder, description=text), problem)
        self.assert_checked(self.build(folder, description="id\tplugin\nlater\tkind\n\nname\tPlugin\nversion\t\n"))
        records = "id\tplugin\nname\tPlugin\nversion\t1\ndepends\t\tcore\nconflicts\t{M}\tx\nevent\tPluginFired\n"
        self.assert_checked(self.build(folder, description=records))

    def test_a_plugin_dll_s_settings_must_be_ones_that_bazaar_can_read(self):
        folder = self.project()
        head = "id\tplugin\nname\tPlugin\nversion\t1\n"
        big = "setting\tBIG\ton-off\tBig\t\ttrue\n"
        pace = "setting\tPACE\tchoice\tPace\t\tSLOW\n"
        slow = "choice\tPACE\tSLOW\tSlow\n"
        bad_name = (
            "gives a setting whose name is empty or holds a character other than a letter, a digit or an underscore"
        )
        not_digits = (
            "gives the number setting STRENGTH a value, lowest or highest that is not a whole number written in digits"
        )
        no_choice_name = (
            "gives a choice record whose name is empty or holds a character other than a letter, a digit or an "
            "underscore, or that has no label, or a field missing or an extra field"
        )
        for text, words in (
            (
                head + "setting\tBIG UNITS\ton-off\tBig\t\ttrue\n",
                bad_name,
            ),
            (
                head + "setting\tBIG\tslider\tBig\t\t1\n",
                "gives the setting BIG a kind other than on-off, number or choice",
            ),
            (
                head + "setting\tBIG\ton-off\t\t\ttrue\n",
                "gives the setting BIG with no label, or with a field missing or an extra field",
            ),
            (
                head + "setting\tBIG\tnumber\tBig\t\t1\t0\n",
                "gives the setting BIG with no label, or with a field missing or an extra field",
            ),
            (
                head + "setting\tBIG\ton-off\tBig\t\t1\n",
                "gives the on-or-off setting BIG a starting value other than true or false",
            ),
            (
                head + "setting\tSTRENGTH\tnumber\tStrength\t\t2*3\t0\t10\n",
                not_digits,
            ),
            (
                head + "setting\tSTRENGTH\tnumber\tStrength\t\t1\t0\t2147483648\n",
                not_digits,
            ),
            (
                head + "setting\tSTRENGTH\tnumber\tStrength\t\t11\t0\t10\n",
                "gives the number setting STRENGTH a starting value outside its lowest and highest",
            ),
            (
                head + "setting\tSTRENGTH\tnumber\tStrength\t\t5\t10\t0\n",
                "gives the number setting STRENGTH a starting value outside its lowest and highest",
            ),
            (head + big + "setting\tBIG\tnumber\tBig\t\t1\t0\t2\n", "gives the setting BIG twice"),
            (head + slow, "gives the choice SLOW to PACE, which is not a choice setting it gives"),
            (
                head + big + "choice\tBIG\tSLOW\tSlow\n",
                "gives the choice SLOW to BIG, which is not a choice setting it gives",
            ),
            (head + pace + slow + "choice\tPACE\tSLOW\tSlower\n", "gives the setting PACE the choice SLOW twice"),
            (head + pace, "gives the choice setting PACE a starting choice that is not one of its choices"),
            (
                head + "setting\tPACE\tchoice\tPace\t\tTURBO\n" + slow,
                "gives the choice setting PACE a starting choice that is not one of its choices",
            ),
            (head + "choice\tPACE\t\tSlow\n", no_choice_name),
            (
                head + "conflicts\t\tgiants\tSMALL\n",
                "names SMALL in a conflict, which is not an on-or-off setting it gives",
            ),
            (
                head + "setting\tSIZE\tnumber\tSize\t\t1\t0\t2\nconflicts\t\tgiants\tSIZE\n",
                "names SIZE in a conflict, which is not an on-or-off setting it gives",
            ),
            (
                head + "conflicts\t\tgiants\t\n",
                "gives a conflicts record that has no plugin ID, or that is missing a field or has an extra field",
            ),
            (
                head + "depends\t\tcore\tBIG\n",
                "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
            ),
        ):
            with self.subTest(text=text):
                problem = "the description in %s %s" % (DLL, words)
                self.assert_problems(folder, self.build(folder, description=text), problem)
        settings = (
            head
            + big
            + "setting\tSTRENGTH\tnumber\tStrength\t\t-3\t-2147483648\t2147483647\n"
            + slow
            + pace
            + "conflicts\t{M}\tgiants\tBIG\n"
        )
        self.assert_checked(self.build(folder, description=settings))

    def test_a_plugin_dll_s_description_must_be_no_longer_than_bazaar_reads(self):
        folder = self.project()
        with open(os.path.join(REPO, "host", "CivHostImage.h")) as f:
            limit = int(re.search(r"#define CIV_IMAGE_TEXT_LIMIT (\d+)", f.read()).group(1))
        start = "id\tplugin\nversion\t1\nname\t"
        longest = start + "x" * (limit - len(start) - 1) + "\n"
        self.assertEqual(len(longest), limit)
        self.assert_checked(self.build(folder, description=longest))
        too_long = "the description in %s is longer than the %d bytes that Bazaar reads" % (DLL, limit)
        self.assert_problems(folder, self.build(folder, description=longest[:-1] + "x\n"), too_long)

    def test_each_vcproj_in_src_builds_one_of_the_mod_s_dlls(self):
        folder = self.project()
        vcproj = os.path.join(folder, "src", "TemplatePlugin.vcproj")
        text = read(vcproj)
        second = os.path.join(folder, "src", "Second.vcproj")
        write(second, text.replace('Name="TemplatePlugin"', 'Name="Second"').replace(DLL, "Second.dll"))
        found = self.start(folder, BAZAAR_SDK_GIVEN=self.sdk)
        self.assertEqual(found["VCPROJS"], '"src\\Second.vcproj" "src\\TemplatePlugin.vcproj"', "in name order")
        self.assertEqual(quoted(found["DLLS"]), ["Second.dll", DLL])
        self.assert_checked(self.build(folder))
        lacks = "it lacks Second.dll, which a project in src builds"
        self.assert_problems(folder, self.build(folder, skip_dll="Second.dll", unlisted_dll="Second.dll"), lacks)
        write(second, text.replace('Name="TemplatePlugin"', 'Name="Second"'))
        words = ["src\\Second.vcproj and src\\TemplatePlugin.vcproj both build " + DLL]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)
        write(second, text.replace(DLL, "Second.dll"))
        named = "src\\Second.vcproj and src\\TemplatePlugin.vcproj are both named TemplatePlugin"
        self.assert_start_stops(folder, [named], BAZAAR_SDK_GIVEN=self.sdk)
        lower = text.replace("$(ProjectName)", "$(projectname)")
        write(second, lower.replace('Name="TemplatePlugin"', 'Name="Second"').replace(DLL, "Second.dll"))
        self.assertEqual(quoted(self.start(folder, BAZAAR_SDK_GIVEN=self.sdk)["DLLS"]), ["Second.dll", DLL])
        write(vcproj, text.replace("$(ProjectDir)out\\obj\\$(ProjectName)", "$(ProjectDir)out\\obj"))
        write(second, read(vcproj).replace('Name="TemplatePlugin"', 'Name="Second"').replace(DLL, "Second.dll"))
        words = ["src\\Second.vcproj and src\\TemplatePlugin.vcproj keep their intermediate files in the same folder"]
        self.assert_start_stops(folder, words, BAZAAR_SDK_GIVEN=self.sdk)

    def test_a_dll_that_exports_only_by_ordinal_is_not_a_plugin_and_not_a_problem(self):
        folder = self.project()
        self.assert_checked(self.build(folder, ordinal_only="Helper.dll"))

    def test_two_plugin_dlls_of_one_mod_must_not_share_a_plugin_id(self):
        folder = self.project()
        self.assert_checked(self.build(folder, dlls=[DLL, "Extra.dll"]))
        shared = "id\tshared\nname\tPlugin\nversion\t1\n"
        problem = 'Extra.dll and %s have the same plugin ID, "shared"' % DLL
        self.assert_problems(folder, self.build(folder, dlls=[DLL, "Extra.dll"], description=shared), problem)
        for first, second in (("Shared", "shared"), ("café", "CAFÉ")):
            with self.subTest(ids=(first, second)):
                texts = {
                    dll: "id\t%s\nname\tPlugin\nversion\t1\n" % i for dll, i in ((DLL, first), ("Extra.dll", second))
                }
                problem = "Extra.dll and %s have the same plugin ID" % DLL
                self.assert_problems(folder, self.build(folder, dlls=[DLL, "Extra.dll"], description=texts), problem)

    def test_a_plugin_dll_must_declare_its_sdk_s_release_too(self):
        folder = self.project()
        self.make_sdk(self.sdk, self.version, release=3)
        self.assert_checked(self.build(folder, api=self.version + ".3"))
        earlier = "declares API %s.2, but the SDK that it was built with is for %s.3" % (self.version, self.version)
        self.assert_problems(folder, self.build(folder, api=self.version + ".2"), earlier)
        unmarked = "declares API %s.0, but the SDK that it was built with is for %s.3" % (self.version, self.version)
        self.assert_problems(folder, self.build(folder, api=self.version), unmarked)

    def test_an_sdk_header_without_a_release_counts_as_the_version_s_first_release(self):
        folder = self.project()
        self.assert_checked(self.build(folder, api=self.version + ".0"))
        self.assert_problems(folder, self.build(folder, api=self.version + ".1"), "declares API %s.1" % self.version)

    def test_a_lua_mod_with_a_plugin_dll_gets_every_check_but_the_api_version(self):
        folder = self.project(LUA_TEMPLATE)
        other = other_version(self.version)
        self.assert_checked(self.build(folder, False, dlls=[DLL], api=other))
        self.assert_problems(
            folder, self.build(folder, False, dlls=[DLL], api=other, unlisted_dll=DLL), "does not list " + DLL
        )
        self.assert_problems(folder, self.build(folder, False, dlls=[DLL], bits=64), "32-bit Windows DLL")

    def test_a_broken_package_is_listed(self):
        folder = self.project()
        self.assert_problems(folder, self.build(folder, broken_modinfo=True), "not valid XML")
        self.assert_problems(folder, self.build(folder, two_modinfo=True), "2 mod descriptions")

    def test_a_package_that_tar_cannot_unpack_is_refused(self):
        folder = self.project()
        found = self.start(folder, BAZAAR_SDK_GIVEN=self.sdk)
        os.makedirs(os.path.join(folder, "Packages"))
        write(os.path.join(folder, "Packages", PACKAGE), "not a package")
        self.assert_problems(folder, self.check(folder, found), "Windows' tar could not unpack the package")

    def test_the_package_must_be_the_one_the_build_made_for_the_mod_version(self):
        folder = self.project()
        found = self.start(folder, BAZAAR_SDK_GIVEN=self.sdk)
        self.assertIn("made 0 packages ending in '(v 1).civ5mod'", self.check(folder, found).stderr)
        for name in (NAME, "Another Name"):
            fake_build.Build(dlls=[DLL], api=self.version, package_name=name).pack(folder)
        self.assertIn("made 2 packages", self.check(folder, found).stderr)
        self.assert_checked(self.build(folder, package_name="Another Name"), "Another Name (v 1).civ5mod")

    # build.cmd run without Visual C++: reaching its "not found" message shows it found the SDK.

    def run_build_cmd(self, folder, *args, **env):
        missing = os.path.join(self.root, "No Visual C++") + "\\"
        return subprocess.run(
            build_sdk.build_command(os.path.join(folder, "build.cmd"), *args),
            env=dict(self.env, VS90COMNTOOLS=missing, **env),
            capture_output=True,
            text=True,
        )

    def assert_found_sdk(self, done):
        self.assertEqual(done.returncode, 1)
        self.assertEqual(done.stdout.strip(), "Visual C++ 2008 was not found.", done.stderr)

    def test_build_cmd_finds_the_sdk_with_and_without_a_folder_given(self):
        self.assert_found_sdk(self.run_build_cmd(self.project(inside=self.sdk)))
        folder = self.project()
        self.assert_found_sdk(self.run_build_cmd(folder, **{self.variable: self.sdk + "\\"}))
        self.assert_found_sdk(self.run_build_cmd(folder, self.sdk + "\\"))

    def test_build_cmd_passes_on_folders_with_brackets_a_caret_and_an_ampersand(self):
        sdk = self.make_sdk(os.path.join(self.root, "Bazaar ^SDK & (x86)"), self.version)
        self.assert_found_sdk(self.run_build_cmd(self.project(inside=os.path.join(self.root, "Mods & (x86)")), sdk))

    def test_build_cmd_stops_with_the_script_s_message_when_no_sdk_is_found(self):
        done = self.run_build_cmd(self.project(), BAZAAR_SDK=self.sdk)
        self.assertEqual((done.returncode, done.stdout), (1, ""))
        self.assertIn("No Bazaar SDK was found", done.stderr)
        self.assertIn("is the variable that Visual C++ reads.", done.stderr)


class SdkBuildTest(unittest.TestCase):
    def test_the_sdk_s_build_of_the_template_fails_without_the_package_check_s_line(self):
        with tempfile.TemporaryDirectory() as folder:
            build_cmd = os.path.join(folder, "build.cmd")
            for lines, passes in (
                ("@echo build: checked Packages\\x\n", True),
                ("@echo built\n", False),
                ("@echo build: checked Packages\\x\n@exit /b 1\n", False),
            ):
                write(build_cmd, lines.replace("\n", "\r\n"))
                with self.subTest(lines=lines), contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(build_sdk.builds_and_passes_its_check(build_cmd, folder), passes)


class OnePlaceTest(unittest.TestCase):
    def test_both_templates_build_scripts_are_the_same(self):
        self.assertTrue(filecmp.cmp(os.path.join(PLUGIN_TEMPLATE, SCRIPT), os.path.join(LUA_TEMPLATE, SCRIPT), False))

    def test_the_build_script_reads_the_exports_that_the_api_header_names(self):
        header = read(os.path.join(REPO, "host", "CivPluginApi.h"))
        script = read(os.path.join(PLUGIN_TEMPLATE, SCRIPT))
        for define in ("CIV_PLUGIN_API_VERSION_NAME", "CIV_PLUGIN_API_RELEASE_NAME"):
            (name,) = re.findall(r'^#define %s "(\w+)"' % define, header, re.M)
            self.assertIn("'%s'" % name, script, define)

    def test_the_build_script_lists_the_versions_and_mod_ids_of_bazaar_s_tools(self):
        versions = known_versions(os.path.join(PLUGIN_TEMPLATE, SCRIPT))
        listed = [(v, entry.mod_id) for v, entry in common.BAZAAR_VERSIONS.items()]
        self.assertEqual(list(versions.items()), listed)
        self.assertEqual(list(versions)[-1], bazaar_version())

    def test_the_guide_s_table_of_mod_ids_has_every_version_the_build_script_lists(self):
        guide = read(GUIDE)
        for listed, mod_id in known_versions(os.path.join(PLUGIN_TEMPLATE, SCRIPT)).items():
            self.assertIn("| %s | `%s` |" % (listed, mod_id), guide)

    def test_both_templates_depend_on_this_version_s_bazaar(self):
        for template in (PLUGIN_TEMPLATE, LUA_TEMPLATE):
            ids = [e.text for e in ElementTree.parse(civ5proj(template)).iter(MSBUILD + "Id")]
            self.assertIn(common.HOST_MOD_ID, ids, template)

    def test_texts_that_name_a_bazaar_version_name_this_branch_s(self):
        names = {
            r"Runs on Bazaar (\d+\.\d+)\.x\.": [
                GUIDE,
                os.path.join(PLUGIN_TEMPLATE, "workshop-description.txt"),
                os.path.join(LUA_TEMPLATE, "workshop-description.txt"),
                os.path.join(SKILLS, "new-lua-mod", "SKILL.md"),
                os.path.join(SKILLS, "new-dll-plugin", "SKILL.md"),
            ],
            r"BAZAAR_SDK_(\d+_\d+)": [
                GUIDE,
                NEW_DLL_PLUGIN,
                os.path.join(SKILLS, "new-dll-plugin", "SKILL.md"),
                os.path.join(
                    SKILLS, "new-dll-plugin", "evals", "score-doubler-builds", "graders", "05-left-machine-alone.md"
                ),
            ],
            r"Bazaar (\d+\.\d+) - Multi-DLL Mod Loader": [
                GUIDE,
                os.path.join(PLUGIN_TEMPLATE, "workshop-description.txt"),
                os.path.join(LUA_TEMPLATE, "workshop-description.txt"),
                os.path.join(SKILLS, "new-lua-mod", "SKILL.md"),
                os.path.join(SKILLS, "new-dll-plugin", "SKILL.md"),
                os.path.join(REPO, "workshop", "bazaar.txt"),
            ],
        }
        for pattern, paths in names.items():
            for path in paths:
                found = {v.replace("_", ".") for v in re.findall(pattern, read(path))}
                self.assertEqual(found, {bazaar_version()}, (pattern, path))

    def test_the_files_a_newer_sdk_replaces_name_no_template_so_they_can_be_copied_over_a_renamed_project(self):
        for template in (PLUGIN_TEMPLATE, LUA_TEMPLATE):
            for name in COPIED_FILES:
                text = read(os.path.join(template, name))
                self.assertEqual([n for n in TEMPLATE_NAMES if n in text], [], os.path.join(template, name))

    def test_the_build_script_is_plain_ascii_which_windows_powershell_reads_without_a_byte_order_mark(self):
        with open(os.path.join(PLUGIN_TEMPLATE, SCRIPT), "rb") as f:
            f.read().decode("ascii")


if __name__ == "__main__":
    unittest.main()
