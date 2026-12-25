# Checks of the build configuration (meson.build) and of the workflow. Standard library only.
# Usage: python3 -I test_build_config.py [source-directory]
import json
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SOURCE_DIRECTORY: Path = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
LIBRARY_SOURCE: str = "facedetectcnn.cpp"
SHA_PATTERN: re.Pattern = re.compile(r"@[0-9a-f]{40}(\s|$)")
COMPILERS: list[str] = ["g++", "clang++", "c++"]
X86_MACHINES: tuple[str, ...] = ("x86_64", "amd64", "i386", "i686", "x86")

CROSS_FILE: str = """[binaries]
cpp = '{compiler}'

[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
"""


class BuildConfigTest(unittest.TestCase):

    def setUp(self) -> None:
        self.directory: Path = Path(tempfile.mkdtemp(prefix="facedetection-config-"))

    def tearDown(self) -> None:
        shutil.rmtree(self.directory, ignore_errors=True)

    def configure(self, arguments: list[str], cross_file: bool = False) -> Path:
        build: Path = self.directory / "build"
        command: list[str] = ["meson", "setup", str(build), str(SOURCE_DIRECTORY), "-Dbuild_vlc_plugin=false"]
        if cross_file:
            path: Path = self.directory / "cross.ini"
            compiler: str = next((found for found in map(shutil.which, COMPILERS) if found), "")
            if not compiler:
                self.skipTest("no C++ compiler found for the cross file")
            path.write_text(CROSS_FILE.format(compiler=Path(compiler).as_posix()))
            command += ["--cross-file", str(path)]
        completed = subprocess.run(command + arguments, capture_output=True, text=True, cwd=self.directory)
        self.assertEqual(0, completed.returncode, completed.stdout + completed.stderr)
        return build

    def library_flags(self, build: Path) -> list[str]:
        commands = json.loads((build / "compile_commands.json").read_text())
        for entry in commands:
            if entry["file"].endswith(LIBRARY_SOURCE):
                return [token.strip('"') for token in entry["command"].split()]
        self.fail("no compile command for " + LIBRARY_SOURCE)

    def option(self, build: Path, name: str):
        completed = subprocess.run(["meson", "introspect", str(build), "--buildoptions"],
                                   capture_output=True, text=True, check=True)
        for entry in json.loads(completed.stdout):
            if entry["name"] == name:
                return entry["value"]
        self.fail("no option " + name)

    def test_default_build_type_is_release(self) -> None:
        build: Path = self.configure(["-Dopenmp=false"])
        self.assertEqual("release", self.option(build, "buildtype"))

    def test_build_type_can_still_be_overridden(self) -> None:
        build: Path = self.configure(["-Dopenmp=false", "-Dbuildtype=debug"])
        self.assertEqual("debug", self.option(build, "buildtype"))

    def test_openmp_false_adds_no_openmp_flag(self) -> None:
        flags: list[str] = self.library_flags(self.configure(["-Dopenmp=false"]))
        self.assertFalse([flag for flag in flags if "openmp" in flag], flags)

    def test_avx512_alone_enables_only_avx512(self) -> None:
        flags: list[str] = self.library_flags(self.configure(["-Dopenmp=false", "-Denable_avx512=true"]))
        self.assertIn("-D_ENABLE_AVX512", flags)
        self.assertNotIn("-D_ENABLE_AVX2", flags)
        self.assertNotIn("-D_ENABLE_NEON", flags)
        self.assertNotIn("-mavx2", flags)

    def test_neon_alone_enables_only_neon(self) -> None:
        flags: list[str] = self.library_flags(self.configure(["-Dopenmp=false", "-Denable_neon=true"]))
        self.assertIn("-D_ENABLE_NEON", flags)
        self.assertNotIn("-D_ENABLE_AVX2", flags)
        self.assertNotIn("-D_ENABLE_AVX512", flags)
        self.assertNotIn("-mavx2", flags)

    def test_default_avx2_is_used_on_x86(self) -> None:
        if platform.machine().lower() not in X86_MACHINES:
            self.skipTest("the host is not an x86 machine")
        flags: list[str] = self.library_flags(self.configure(["-Dopenmp=false"]))
        self.assertIn("-D_ENABLE_AVX2", flags)
        self.assertIn("-mavx2", flags)

    def test_arm_gets_no_avx2_flag(self) -> None:
        build: Path = self.configure(["-Dopenmp=false"], cross_file=True)
        flags: list[str] = self.library_flags(build)
        self.assertNotIn("-mavx2", flags)
        self.assertNotIn("-D_ENABLE_AVX2", flags)


class WorkflowTest(unittest.TestCase):

    def setUp(self) -> None:
        self.text: str = (SOURCE_DIRECTORY / ".github" / "workflows" / "build.yml").read_text()

    def test_release_metadata_uses_no_fixed_delimiter(self) -> None:
        self.assertNotIn("META_EOF", self.text)

    def test_workflow_holds_no_mutable_third_party_action(self) -> None:
        for reference in re.findall(r"uses:\s*(\S+)", self.text):
            if not reference.startswith("actions/"):
                self.assertRegex(reference + "\n", SHA_PATTERN, reference)

    def test_plugin_dependencies_are_checked_before_packaging(self) -> None:
        self.assertLess(self.text.index("Check plugin dependencies"), self.text.index("Package artifacts"))

    def test_macos_libvlccore_gets_a_relocatable_install_name(self) -> None:
        core: str = self.text[self.text.index("Build VLC 4 core"):self.text.index("      - name: Configure")]
        self.assertIn("install_name_tool -id \"@rpath/", core)
        self.assertLess(core.index("meson install"), core.index("install_name_tool"))
        self.assertLess(core.index("install_name_tool"), core.index("vlc-plugin.pc"))


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
