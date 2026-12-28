#!/usr/bin/env python3
# ps5-native-app-boilerplate - Host tooling regression tests.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Exercises identity initialization and deployment resolution without a console.

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[1]


class ToolTests(unittest.TestCase):
    def run_init(self, param, **values):
        environment = os.environ.copy()
        environment.update(values)
        return subprocess.run(
            ["bash", str(ROOT / "tools/init-project.sh"), str(param)],
            cwd=ROOT,
            env=environment,
            check=False,
            capture_output=True,
            text=True,
        )

    def test_init_coordinates_media_identity(self):
        with tempfile.TemporaryDirectory() as directory:
            param = Path(directory) / "param.json"
            param.write_text(
                json.dumps(
                    {
                        "contentId": "UP9000-PPSA99999_00-HELLOWORLD000001",
                        "localizedParameters": {
                            "defaultLanguage": "en-US",
                            "en-US": {"titleName": "Old"},
                        },
                        "gameIntent": {"permittedIntents": [{"intentType": "launchActivity"}]},
                    }
                ),
                encoding="utf-8",
            )
            result = self.run_init(
                param,
                TITLE_ID="PPSA12345",
                APP_NAME="Moon Client",
                APP_CATEGORY="media",
                CONTENT_SUFFIX="MOONCLIENT000001",
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            configured = json.loads(param.read_text(encoding="utf-8"))
            self.assertEqual(configured["titleId"], "PPSA12345")
            self.assertEqual(configured["conceptId"], "12345")
            self.assertEqual(configured["contentId"], "UP9000-PPSA12345_00-MOONCLIENT000001")
            self.assertEqual(configured["localizedParameters"]["en-US"]["titleName"], "Moon Client")
            self.assertEqual(configured["applicationCategoryType"], 65536)
            self.assertEqual(configured["contentBadgeType"], 2)
            self.assertNotIn("gameIntent", configured)

    def test_init_rejects_invalid_title_without_rewriting(self):
        with tempfile.TemporaryDirectory() as directory:
            param = Path(directory) / "param.json"
            original = '{"contentId":"UP9000-PPSA99999_00-HELLOWORLD000001"}\n'
            param.write_text(original, encoding="utf-8")
            result = self.run_init(param, TITLE_ID="PPSA12", APP_NAME="Broken")
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(param.read_text(encoding="utf-8"), original)

    def test_init_derives_game_suffix_and_preserves_mode(self):
        with tempfile.TemporaryDirectory() as directory:
            param = Path(directory) / "param.json"
            param.write_text(
                json.dumps(
                    {
                        "contentId": "UP9000-PPSA99999_00-HELLOWORLD000001",
                        "localizedParameters": {
                            "defaultLanguage": "en-US",
                            "en-US": {"titleName": "Old"},
                        },
                    }
                ),
                encoding="utf-8",
            )
            param.chmod(0o640)
            result = self.run_init(
                param, TITLE_ID="PPSA54321", APP_NAME="Native Sample", CONTENT_SUFFIX=""
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            configured = json.loads(param.read_text(encoding="utf-8"))
            self.assertEqual(configured["contentId"], "UP9000-PPSA54321_00-NATIVESAMPLE0000")
            self.assertEqual(configured["applicationCategoryType"], 0)
            self.assertEqual(configured["contentBadgeType"], 1)
            self.assertEqual(
                configured["gameIntent"]["permittedIntents"],
                [{"intentType": "launchActivity"}],
            )
            self.assertEqual(param.stat().st_mode & 0o777, 0o640)

    def test_undeploy_dry_run_resolves_only_current_title(self):
        environment = os.environ.copy()
        environment.update(PS5_HOST="192.0.2.1", DEPLOY_DRY_RUN="1")
        result = subprocess.run(
            ["bash", str(ROOT / "tools/deploy.sh"), "undeploy"],
            cwd=ROOT,
            env=environment,
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        param = json.loads((ROOT / "sce_sys/param.json").read_text(encoding="utf-8"))
        title = param["titleId"]
        self.assertIn(f"/data/homebrew/{title}/", result.stdout)
        # An image left by an older version is still cleaned up.
        self.assertIn(f"{title}.{{ffpkg,ffpfsc}}", result.stdout)
        self.assertIn("no network request was sent", result.stdout)

    def test_deploy_dry_run_uses_mocked_build_and_no_network(self):
        with tempfile.TemporaryDirectory() as directory:
            sandbox = Path(directory)
            (sandbox / "tools").mkdir()
            (sandbox / "sce_sys").mkdir()
            shutil.copy2(ROOT / "tools/deploy.sh", sandbox / "tools/deploy.sh")
            (sandbox / "sce_sys/param.json").write_text(
                '{"titleId":"PPSA12345"}\n', encoding="utf-8"
            )

            mock_bin = sandbox / "mock-bin"
            mock_bin.mkdir()
            mock_make = mock_bin / "make"
            mock_make.write_text(
                "#!/usr/bin/env bash\n"
                "printf '%s\\n' \"$*\" > \"$MOCK_ROOT/make-arguments\"\n"
                "mkdir -p \"$MOCK_ROOT/dist/PPSA12345/sce_sys\"\n"
                "printf eboot > \"$MOCK_ROOT/dist/PPSA12345/eboot.bin\"\n"
                "printf param > \"$MOCK_ROOT/dist/PPSA12345/sce_sys/param.json\"\n",
                encoding="utf-8",
            )
            mock_make.chmod(0o755)

            environment = os.environ.copy()
            environment.update(
                PS5_HOST="192.0.2.1",
                DEPLOY_DRY_RUN="1",
                MOCK_ROOT=str(sandbox),
                PATH=f"{mock_bin}{os.pathsep}{environment['PATH']}",
            )
            result = subprocess.run(
                ["bash", str(sandbox / "tools/deploy.sh")],
                cwd=sandbox,
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("/data/homebrew/PPSA12345/\n", result.stdout)
            self.assertIn("Would publish 2 files", result.stdout)
            self.assertIn("no network request was sent", result.stdout)
            built = sandbox / "make-arguments"
            self.assertEqual(built.read_text(encoding="utf-8").split()[-1], "app")

            # The folder is the only output: an image format is refused before any build.
            built.unlink()
            environment["DEPLOY_FORMAT"] = "ffpkg"
            refused = subprocess.run(
                ["bash", str(sandbox / "tools/deploy.sh")],
                cwd=sandbox,
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(refused.returncode, 2, refused.stdout)
            self.assertIn("DEPLOY_FORMAT", refused.stderr)
            self.assertFalse(built.exists())

    def test_automation_builds_the_zip_only(self):
        workflow = (ROOT / ".github/workflows/tooling.yml").read_text(encoding="utf-8")
        self.assertNotIn("ffpfsc", workflow.lower())
        self.assertNotIn("mkpfs", workflow.lower())
        self.assertIn("run: make app", workflow)
        self.assertIn('sha256sum "$TITLE_ID.zip" > SHA256SUMS', workflow)
        self.assertIn('assets=("release/$FOLDER_ZIP" "release/$CHECKSUM")', workflow)
        # The ZIP is attested (signed provenance) once final, before the upload.
        attest = (
            "uses: actions/attest@1e69f48acb82d1966a394da916b4c1698aa569d6"
            " # v4.2.2"
        )
        self.assertEqual(workflow.count(attest), 1)
        checked = workflow.index("- name: Check every ZIP entry is stored as 0777\n")
        upload = workflow.index("- name: Upload build\n")
        self.assertLess(checked, workflow.index(attest))
        self.assertLess(workflow.index(attest), upload)
        self.assertIn("subject-path: dist/${{ env.TITLE_ID }}.zip\n", workflow)
        self.assertIn(
            "if: github.event_name != 'pull_request' && !github.event.repository.private\n",
            workflow,
        )
        needed = ("contents: read", "id-token: write", "attestations: write")
        for permission in needed:
            self.assertIn(f"      {permission}\n", workflow)

        # No image is built: no target, no build mode, no script branch, no tooling.
        gone = ("ffpkg", "ffpfsc", "exfat", "ufs2tool", "mkpfs")
        for name in ("Makefile", "tools/build.sh", "build.ps1",
                     ".github/workflows/tooling.yml"):
            text = (ROOT / name).read_text(encoding="utf-8").lower()
            for word in gone:
                self.assertNotIn(word, text, name)
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertNotIn("\npackages:", makefile)
        self.assertNotIn("DEPLOY_FORMAT", makefile)
        self.assertNotIn("OutputFormat", (ROOT / "build.ps1").read_text(encoding="utf-8"))
        for name in ("setup-packaging-dependencies.sh", "setup-ffpkg-tooling.ps1",
                     "setup-mkpfs-tooling.ps1", "pack-exfat.py"):
            self.assertFalse((ROOT / "tools" / name).exists(), name)
        # A deploy builds and uploads the folder; it only deletes an old image.
        deploy = (ROOT / "tools/deploy.sh").read_text(encoding="utf-8")
        self.assertIn('make -C "$root" --no-print-directory app\n', deploy)
        self.assertNotIn("$format", deploy)

    def test_release_job_never_replaces_published_files(self):
        workflow = (ROOT / ".github/workflows/tooling.yml").read_text(encoding="utf-8")
        self.assertNotIn("--clobber", workflow)
        self.assertNotIn("delete-asset", workflow)
        self.assertNotIn("gh release edit", workflow)
        # One upload, to a release that has no ZIP yet; one warning otherwise.
        self.assertEqual(workflow.count("gh release upload"), 1)
        self.assertIn("--json assets --jq '.assets[].name'", workflow)
        self.assertIn("::warning title=Release files not from this run::", workflow)

    def test_race_check_is_a_job_the_release_does_not_wait_for(self):
        workflow = (ROOT / ".github/workflows/tooling.yml").read_text(encoding="utf-8")
        build = workflow.index("\n  build:\n")
        race = workflow.index("\n  race:\n")
        release = workflow.index("\n  release:\n")
        self.assertLess(build, race)
        self.assertLess(race, release)
        job = workflow[race:release]
        self.assertIn("make test-race\n", job)
        self.assertNotIn("make test-race", workflow[build:race])
        # A race found fails its own check; the release waits for the build alone.
        self.assertEqual(workflow.count("needs:"), 1)
        self.assertIn("    needs: build\n", workflow[release:])
        self.assertNotIn("needs.race", workflow)
        # ThreadSanitizer's objects have a cache of their own: neither job restores
        # the other's.
        self.assertIn("key: ccache-race-", job)
        self.assertIn("            ccache-race-", job)
        self.assertNotIn("ccache-race-", workflow[build:race])
        self.assertNotIn(" ccache-${{", job)
        # It runs the same pinned actions as the build, and no others.
        used = [line.strip() for line in job.splitlines() if "uses:" in line]
        self.assertEqual(len(used), 2)
        for line in used:
            self.assertIn(line, workflow[build:race])
        # No write access and no secrets in a job that only tests.
        self.assertNotIn("permissions:", job)
        self.assertNotIn("secrets.", job)
        self.assertNotIn("github.token", job)

    def test_pull_request_builds_are_named_and_labelled(self):
        workflow = (ROOT / ".github/workflows/tooling.yml").read_text(encoding="utf-8")
        self.assertIn(
            'echo "artifact=${GITHUB_REPOSITORY##*/}-PR$PR_NUMBER-$short" >> "$GITHUB_OUTPUT"',
            workflow,
        )
        self.assertIn('echo "BUILD_LABEL=PR $PR_NUMBER, $short" >> "$GITHUB_ENV"', workflow)
        self.assertIn("name: ${{ steps.label.outputs.artifact }}", workflow)
        # The release job still finds a tag's build under its commit.
        self.assertIn('--name "orion-media-center-$GITHUB_SHA"', workflow)
        self.assertIn('echo "artifact=orion-media-center-$GITHUB_SHA" >> "$GITHUB_OUTPUT"', workflow)
        # A contributor's code is never built with write access or secrets.
        self.assertNotIn("pull_request_target:", workflow)
        build = (ROOT / "tools/build.sh").read_text(encoding="utf-8")
        self.assertIn('> "$app/build-label.txt"', build)
        self.assertIn("{1,40}$", build)
        self.assertLess(build.index("BUILD_LABEL must be"), build.index("ninja_run\n\napp="))

    def test_build_label_is_checked_before_anything_is_built(self):
        build = (ROOT / "tools/build.sh").read_text(encoding="utf-8")
        start = build.index("if [[ -n ${BUILD_LABEL:-} ]]; then")
        check = build[start : build.index("\nfi\n", start) + 4]
        cases = {
            "PR 12, 1a2b3c4": 0,
            "pacing_test-2.#1": 0,
            "x" * 40: 0,
            "x" * 41: 2,
            "PR 12; rm -rf": 2,
            "line\nbreak": 2,
            "$(id)": 2,
            "a/b": 2,
        }
        for label, expected in cases.items():
            environment = os.environ.copy()
            environment["BUILD_LABEL"] = label
            result = subprocess.run(
                ["bash", "-c", "set -euo pipefail\n" + check],
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, expected, label)

    def package_check(self, sandbox, *places, user):
        """The check run by that user, in a copy of the repository in `sandbox`."""
        (sandbox / "tools").mkdir(exist_ok=True)
        shutil.copy2(ROOT / "tools/package-check.py", sandbox / "tools")
        return subprocess.run(
            ["python3", str(sandbox / "tools/package-check.py"), *map(str, places)],
            env={**os.environ, "HOME": f"/home/{user}", "LOGNAME": user, "USER": user},
            check=False,
            capture_output=True,
            text=True,
        )

    # A stand-in for a GoogleTest program: ten tests, of which each part runs its share.
    PROGRAM = """#!/bin/sh
for argument; do case $argument in
    --gtest_list_tests) echo Suite.; seq -f '  Test%g  # GetParam() = 1' "${TESTS:-10}"; exit ;;
esac; done
echo "part ${GTEST_SHARD_INDEX:-alone} of ${GTEST_TOTAL_SHARDS:-1}: $* in $TMPDIR" >>"$SAID"
[ "${GTEST_SHARD_INDEX:-}" = "${LEAVES:-none}" ] && touch "$TMPDIR/left"
[ "${GTEST_SHARD_INDEX:-}" = "${STOPS:-none}" ] && exit 0
[ "${GTEST_SHARD_INDEX:-}" = "${FAILS:-none}" ] && echo "Suite.Test3 went wrong" && exit 1
echo "[  PASSED  ] $((${TESTS:-10} / ${GTEST_TOTAL_SHARDS:-1})) tests."
"""

    def run_parts(self, *arguments, **values):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            program = folder / "unit_tests"
            program.write_text(self.PROGRAM, encoding="utf-8")
            program.chmod(0o755)
            (folder / "said").touch()
            environment = {**os.environ, "TMPDIR": directory, "SAID": str(folder / "said"),
                           "TEST_SHARDS": "5", "TEST_SEED": "", **values}
            run = subprocess.run(["bash", str(ROOT / "tools/run-tests.sh"), str(program), *arguments],
                                 env=environment, check=False, capture_output=True, text=True)
            said = sorted((folder / "said").read_text(encoding="utf-8").splitlines())
            left = [found.name for found in folder.glob("orion-tests.*/*/*")]
            return run, said, left

    def test_the_tests_run_in_parts_that_add_up(self):
        run, said, left = self.run_parts("--gtest_filter=Suite.*", TEST_SEED="4242")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("10 tests in 5 parts (order seed 4242)", run.stdout)
        self.assertIn("10 tests passed in 5 parts", run.stdout)
        self.assertEqual([line.split(":")[0] for line in said], [f"part {n} of 5" for n in range(5)])
        for line in said:
            self.assertIn("--gtest_shuffle --gtest_random_seed=4242 --gtest_filter=Suite.*", line)
        # No two of them share a folder, and none is left when the tests left nothing in it.
        self.assertEqual(len({line.split(" in ")[1] for line in said}), 5)
        self.assertEqual(left, [])
        self.assertNotIn("left files", run.stdout)

    def test_a_part_that_fails_is_shown_and_fails_the_run(self):
        run, said, _ = self.run_parts(FAILS="3")
        self.assertEqual(run.returncode, 1)
        self.assertIn("Suite.Test3 went wrong", run.stdout)
        self.assertIn("1 of 5 parts failed", run.stdout)
        self.assertEqual(len(said), 5)

    def test_a_part_that_ends_early_fails_the_run(self):
        run, _, _ = self.run_parts(STOPS="2")
        self.assertEqual(run.returncode, 1)
        self.assertIn("Only 8 of 10 tests ran", run.stdout)

    def test_what_a_test_left_behind_is_kept_and_named(self):
        run, _, left = self.run_parts(LEAVES="1")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("The tests left files in ", run.stdout)
        self.assertEqual(left, ["left"])

    def test_parts_run_without_networks_of_their_own_too(self):
        with tempfile.TemporaryDirectory() as directory:
            refuses = Path(directory) / "unshare"
            refuses.write_text("#!/bin/sh\necho 'unshare failed: Operation not permitted' >&2\nexit 1\n",
                               encoding="utf-8")
            refuses.chmod(0o755)
            run, said, _ = self.run_parts(PATH=directory + os.pathsep + os.environ["PATH"])
        self.assertEqual((run.returncode, run.stderr), (0, ""), run.stdout)
        self.assertIn(", all on the network of this PC", run.stdout)
        self.assertIn("10 tests passed in 5 parts", run.stdout)
        self.assertEqual(len(said), 5)

    def test_a_single_test_runs_as_it_is(self):
        run, said, _ = self.run_parts(TESTS="1")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertEqual([line.split(":")[0] for line in said], ["part alone of 1"])
        self.assertIn("[  PASSED  ] 1 tests.", run.stdout)
        run, said, _ = self.run_parts(TESTS="0")
        self.assertEqual((run.returncode, said), (1, []))
        self.assertIn("No test has that name", run.stderr)

    def test_package_check_finds_whose_pc_a_build_was_made_on(self):
        with tempfile.TemporaryDirectory() as directory:
            sandbox = Path(directory)
            app = sandbox / "dist/PPSA12345"
            (app / "assets").mkdir(parents=True)
            archive = sandbox / "dist/PPSA12345.zip"
            holds = {
                # As the compiler left it, between other bytes.
                "eboot.bin": b"\x7fELF\x00/home/lantern-keeper/orion/src/a.c\x00\xff"
                             b"/home/runner/openssl/b.c\x00",
                "assets/notes.txt": b"Drawn by Lantern-Keeper\n",
                "assets/lantern-keeper.png": b"a picture",
                "assets/lang.txt": b"The lantern-keepers of /home/lantern-keepers2/a\n",
            }
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as target:
                for name, data in holds.items():
                    (app / name).write_bytes(data)
                    target.writestr(f"PPSA12345/{name}", data)
            for place, inside in ((app, ""), (archive, "PPSA12345/")):
                result = self.package_check(sandbox, place, user="lantern-keeper")
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                found = [line.split(": ", 1)[1] for line in result.stdout.splitlines()[:-1]]
                self.assertEqual(sorted(found), sorted([
                    f"{inside}eboot.bin: <home>/orion/src/a.c",
                    f"{inside}assets/notes.txt: <user>",
                    f"{inside}assets/<user>.png: <user>.png",
                ]))
                self.assertIn("3 to put right", result.stdout)
                self.assertNotIn("lantern", (result.stdout + result.stderr).lower())
            # Another PC's build of the same: these names are nobody's there.
            result = self.package_check(sandbox, app, archive, user="tide-watcher")
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("8 files", result.stdout)

    def test_package_check_knows_a_name_from_a_word(self):
        with tempfile.TemporaryDirectory() as directory:
            sandbox = Path(directory)
            app = sandbox / "app"
            app.mkdir()
            program = app / "eboot.bin"
            # A short name is a word, and turns up by chance: only a folder of it counts.
            program.write_bytes(b"a kit of parts\x00kit\x00/home/kitchen/a.c\x00")
            self.assertEqual(self.package_check(sandbox, app, user="kit").returncode, 0)
            for path, shown in ((b"C:\\Users\\Kit\\a.c", "<user>\\a.c"),
                                (b"/home/kit/a.c", "<home>/a.c")):
                program.write_bytes(b"\x01" + path + b"\x00")
                result = self.package_check(sandbox, app, user="kit")
                self.assertEqual(result.returncode, 1, path)
                self.assertIn(f"eboot.bin: {shown}\n", result.stdout)
            # A name many PCs share says nothing; the folder it was built in does.
            program.write_bytes(b"/home/runner/openssl/a.c\x00")
            self.assertEqual(self.package_check(sandbox, app, user="runner").returncode, 0)
            program.write_bytes(f"-I{sandbox.resolve()}/src/a.hpp".encode())
            result = self.package_check(sandbox, app, user="runner")
            self.assertEqual(result.returncode, 1)
            self.assertIn("eboot.bin: <repository>/src/a.hpp\n", result.stdout)
            # Nothing looked at is nothing proved.
            program.write_bytes(b"a kit of parts")
            result = self.package_check(sandbox, app, sandbox / "app.zip", user="kit")
            self.assertEqual(result.returncode, 1)
            self.assertIn("app.zip: nothing to look through", result.stdout)
            self.assertEqual(self.package_check(sandbox, user="kit").returncode, 2)
        # The release check looks at both: what is copied and what is published.
        release = (ROOT / "tools/release-check.sh").read_text(encoding="utf-8")
        check = '\nstep names python3 tools/package-check.py "dist/$title" "dist/$title.zip"\n'
        self.assertLess(release.index("\nstep build make\n"), release.index(check))

    def test_app_names_its_source_files_from_the_repository_on(self):
        compiler = shutil.which("clang-18") or shutil.which("clang")
        if not compiler:
            self.skipTest("Clang is required")
        with tempfile.TemporaryDirectory(prefix="a folder ") as directory:
            sandbox = Path(directory)
            for folder in ("tooling", "src"):
                (sandbox / folder).mkdir()
            shutil.copy2(ROOT / "tooling/prospero-clang18", sandbox / "tooling")
            source = sandbox / "src/named.c"
            source.write_text("const char *const name = __FILE__;\n", encoding="utf-8")
            built = sandbox / "named.o"
            result = subprocess.run(
                ["sh", str(sandbox / "tooling/prospero-clang18"), "-O2", "-c", str(source),
                 "-o", str(built)],
                env={**os.environ, "PS5_CLANG": compiler, "PS5_PAYLOAD_SDK": str(sandbox / "sdk"),
                     "USE_CCACHE": "0"},
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(b"src/named.c\0", built.read_bytes())
            self.assertNotIn(directory.encode(), built.read_bytes())

    def test_payloads_name_their_source_files_from_the_repository_on(self):
        scripts = sorted((ROOT / "payload").glob("*/build.sh"))
        self.assertGreaterEqual(len(scripts), 6)
        with tempfile.TemporaryDirectory() as directory:
            sandbox = Path(directory)
            sdk = sandbox / "sdk"
            compiler = sdk / "bin/prospero-clang"
            compiler.parent.mkdir(parents=True)
            compiler.write_text(
                "#!/usr/bin/env bash\nprintf '%s\\n' \"$@\" > \"$ASKED\"\n", encoding="utf-8"
            )
            compiler.chmod(0o755)
            # One of them looks for its library first.
            for name in ("lib/libsqlite3.a", "include/sqlite3.h"):
                file = sandbox / "sysroot/user/homebrew" / name
                file.parent.mkdir(parents=True, exist_ok=True)
                file.touch()
            for script in scripts:
                name = script.parent.name
                asked = sandbox / f"{name}.txt"
                needs = [str(sandbox / "sysroot")] if name == "playtime" else []
                result = subprocess.run(
                    ["bash", str(script), str(sdk), *needs, str(sandbox / f"out/{name}.elf")],
                    env={**os.environ, "ASKED": str(asked)},
                    check=False,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f"-ffile-prefix-map={ROOT}=.", asked.read_text().splitlines(), name)

    def test_native_writer_anchors_relro_and_checks_load_congruence(self):
        source = (ROOT / "tooling/native/sce_module_writer.cpp").read_text(
            encoding="utf-8"
        )
        # RELRO is anchored at its first section: .data.rel.ro whenever lld
        # keeps it, otherwise the GOT, so a program without relocated
        # read-only data still converts.
        self.assertIn("relro_origin(image, relro_start)", source)
        self.assertIn('if (input.name == ".data.rel.ro")', source)
        self.assertIn("relro_source.file_offset", source)
        self.assertIn(
            "header.offset % header.alignment == header.address % header.alignment",
            source,
        )
        self.assertNotIn("const std::uint64_t relro_file = got.file_offset", source)


if __name__ == "__main__":
    unittest.main()
