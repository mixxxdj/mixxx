import contextlib
import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from lxml import etree

from ts_placeholder_check import check_translations, main, mismatch, xml_text

SL_FORMS = (
    "<numerusform>Brisanje ocen za %1 skladbe</numerusform>"
    "<numerusform>Brisanje ocen za %1 skladb</numerusform>"
    "<numerusform>Brisanje ocen za %1 skladb</numerusform>"
    "<numerusform>Brisanje ocen za %1 skladb</numerusform>"
)


def message(source, translation, attributes="", numerus=False, comment=""):
    plural = ' numerus="yes"' if numerus else ""
    return (
        f"<message{plural}>\n"
        f"<source>{source}</source>\n"
        f"<comment>{comment}</comment>\n"
        f"<translation{attributes}>{translation}</translation>\n"
        "</message>\n"
    )


def document(*messages, language="sl"):
    return (
        f'<TS version="2.1" language="{language}">\n'
        "<context>\n<name>WTrackMenu</name>\n"
        + "".join(messages)
        + "</context>\n</TS>\n"
    ).encode("utf-8")


def plural_forms(*forms):
    return "".join(f"<numerusform>{form}</numerusform>" for form in forms)


class PlaceholderTest(unittest.TestCase):
    def test_reordering_and_repeated_counts(self):
        self.assertEqual(mismatch("%1 %2 %1", "%2 %1 %1"), "")

    def test_missing_and_extra(self):
        self.assertEqual(
            mismatch("%1 %2", "%2 %3"), "missing: %1 (x1); extra: %3 (x1)"
        )

    def test_repeated_missing_and_extra(self):
        self.assertEqual(mismatch("%1 %1", "%1"), "missing: %1 (x1)")
        self.assertEqual(mismatch("%1", "%1 %1 %1"), "extra: %1 (x2)")

    def test_multi_digit_and_zero(self):
        self.assertEqual(mismatch("%1 %10 %99 %0", "%0 %99 %10 %1"), "")
        self.assertEqual(
            mismatch("%10", "%1"), "missing: %10 (x1); extra: %1 (x1)"
        )

    def test_localized(self):
        self.assertEqual(mismatch("%L1 %L10 %Ln", "%Ln %L10 %L1"), "")
        self.assertEqual(
            mismatch("%L1", "%1"), "missing: %L1 (x1); extra: %1 (x1)"
        )

    def test_malformed(self):
        for valid, invalid in (
            ("%1", "% 1"),
            ("%1", "1%"),
            ("%10", "10%"),
            ("%L1", "%L 1"),
            ("%n", "% n"),
        ):
            with self.subTest(invalid=invalid):
                error = mismatch(valid, invalid)
                self.assertIn(f"missing: {valid} (x1)", error)
                self.assertIn("possible malformed placeholder", error)

    def test_no_placeholders_and_literal_percent(self):
        self.assertEqual(mismatch("Volume 50%", "Lautstärke 50 %"), "")
        self.assertEqual(mismatch("100% and %", "% 100"), "")
        self.assertEqual(mismatch("1%", "1%"), "")
        self.assertEqual(mismatch("Deck %1, 50%", "50 %, platine %1"), "")
        self.assertEqual(mismatch("Gain %1%", "%1 %"), "")
        self.assertEqual(mismatch("One beat", "Un temps %1"), "extra: %1 (x1)")

    def test_prefix_percent_literals(self):
        for number in ("10", "50", "90", "100"):
            with self.subTest(number=number):
                self.assertEqual(mismatch(f"{number}%", f"%{number}"), "")
        self.assertEqual(mismatch("Deck %1, 50%", "%50, Deck %1"), "")
        self.assertIn("extra: %5", mismatch("50%", "%5"))
        self.assertIn("extra: %1", mismatch("Deck 1", "Deck %1"))
        self.assertIn("extra: %50", mismatch("50%", "%50 %50"))
        self.assertIn("missing: %1", mismatch("Deck %1, 50%", "%50"))
        self.assertIn("extra: %50", mismatch("Gain %50%", "%50 %50"))

    def test_decimal_prefix_percent_literals(self):
        for source, translation in (
            ("12.5%", "%12.5"),
            ("1.5%", "%1,5"),
            ("0.5%", "%0.5"),
            ("12,5%", "%12,5"),
            ("Deck 12.5% gain", "Deck %12,5 gain"),
            ("12.5% of %1", "%12.5 de %1"),
        ):
            with self.subTest(source=source, translation=translation):
                self.assertEqual(mismatch(source, translation), "")
        self.assertIn("extra: %12", mismatch("12.5%", "%12"))
        self.assertIn("extra: %12", mismatch("12.5%", "%12.4"))
        self.assertIn("extra: %12", mismatch("12.5%", "%12.5 %12.5"))

    def test_static_url_percent_encoding(self):
        self.assertEqual(mismatch("HE-AAC", "https://example.org/AAC%2B"), "")
        self.assertEqual(
            mismatch(
                "https://example.org/x%20y", "https://example.org/x%20y%20z"
            ),
            "",
        )
        self.assertIn(
            "extra: %1", mismatch("Website", "https://example.org/%1")
        )
        self.assertIn(
            "missing: %1",
            mismatch("https://example.org/%1", "https://example.org/"),
        )
        self.assertIn(
            "missing: %20",
            mismatch("URL %1 https://example.org/%20", "%1"),
        )

    def test_percent_followed_by_ordinary_n_words(self):
        for translation in (
            "100% n'est pas",
            "50% n°",
            "50% né",
            "50 % n°",
            "50% næ",
        ):
            with self.subTest(translation=translation):
                self.assertEqual(
                    mismatch("%n track(s)", translation, True), ""
                )

    def test_implicit_count_cannot_hide_malformed_or_partial_count(self):
        self.assertIn("missing: %n", mismatch("%n", "% n", True))
        self.assertIn("missing: %n", mismatch("%n", "% L n", True))
        self.assertIn("missing: %n", mismatch("%n %n", "%n", True))
        self.assertEqual(mismatch("%n %1", "one item %1", True), "")
        self.assertIn("extra: %1", mismatch("%n", "%1", True))

    def test_implicit_count_does_not_hide_wrong_count_marker(self):
        self.assertEqual(
            mismatch("%n", "one %Ln", True),
            "missing: %n (x1); extra: %Ln (x1)",
        )
        self.assertEqual(
            mismatch("%Ln", "one %n", True),
            "missing: %Ln (x1); extra: %n (x1)",
        )
        self.assertEqual(mismatch("%n %Ln", "%n", True), "missing: %Ln (x1)")
        self.assertEqual(mismatch("%n %Ln", "one item", True), "")


class TranslationTest(unittest.TestCase):
    def check(self, current, previous=None, fails=True):
        stderr = io.StringIO()
        with contextlib.redirect_stderr(stderr):
            result = check_translations(
                "res/translations/mixxx_sl.ts", current, previous
            )
        self.assertEqual(result, fails, stderr.getvalue())
        return stderr.getvalue()

    def test_xml_escaping_and_multiline(self):
        current = document(
            message(
                "&lt;b&gt;%1&lt;/b&gt; &amp; %2",
                "%2 &amp;\n&lt;b&gt;%1&lt;/b&gt;",
            )
        )
        self.check(current, fails=False)
        # AI-generated draft; review before submission.
        # Replace the translation only, not the source.
        # End AI-generated draft.
        broken = current.replace(
            b"%2 &amp;\n&lt;b&gt;%1", b"%2 &amp;\n&lt;b&gt;1%"
        )
        output = self.check(broken, current)
        self.assertIn("Source: '<b>%1</b> & %2'", output)
        self.assertIn("missing: %1", output)
        self.assertIn("mixxx_sl.ts:7: WTrackMenu", output)

    def test_qt_byte_elements(self):
        self.check(
            document(message("%1", '<byte value="37"/>1')),
            fails=False,
        )
        output = self.check(document(message("%1", '%<byte value="x20"/>1')))
        self.assertIn("missing: %1", output)
        self.assertIn("possible malformed placeholder: '% 1'", output)

    def test_qt_byte_conversion(self):
        for value, expected in (
            ("0", ""),
            ("x0", ""),
            ("X25", ""),
            ("x10000", "\x00"),
            ("x10025", "%"),
        ):
            with self.subTest(value=value):
                element = etree.fromstring(
                    f'<translation><byte value="{value}"/>1</translation>'
                )
                self.assertEqual(xml_text(element), expected + "1")

    def test_inactive_translations(self):
        for status in ("unfinished", "obsolete", "vanished"):
            with self.subTest(status=status):
                self.check(
                    document(message("%1", "", f' type="{status}"')),
                    fails=False,
                )

    def test_newly_finished(self):
        previous = document(message("%1", "one", ' type="unfinished"'))
        current = document(message("%1", "one"))
        self.check(current, previous)

    def test_real_slovenian_regression(self):
        source = "Clearing rating of %n track(s)"
        current = document(message(source, SL_FORMS, numerus=True))
        output = self.check(current)
        for i in range(1, 5):
            self.assertIn(f"plural form {i}: missing: %n", output)
        self.assertEqual(output.count("extra: %1"), 4)
        fixed = current.replace(b"%1", b"%n")
        self.check(fixed, current, fails=False)

    def test_changed_individual_form_only(self):
        source = "%n track(s) in %1"
        previous = document(
            message(
                source,
                "\n" + plural_forms("%n", "%n %1", "%n %1", "%n %1"),
                numerus=True,
            )
        )
        current = previous.replace(
            b"<numerusform>%n %1</numerusform>",
            b"<numerusform>%n\nchanged</numerusform>",
            1,
        )
        output = self.check(current, previous)
        self.assertIn("plural form 2: missing: %1", output)
        self.assertNotIn("plural form 1:", output)

    def test_location_only_and_unchanged_historical_violation(self):
        old = document(message("Deck %1", "Deck one"), message("FX %2", "%2"))
        current = old.replace(
            b"<source>Deck", b"<location line='10'/>\n<source>Deck"
        )
        current = current.replace(b"<translation>%2", b"<translation>FX %2")
        self.check(current, old, fails=False)
        self.check(
            current.replace(b"FX %2</translation>", b"FX</translation>"), old
        )

    def test_source_change(self):
        old = document(message("Deck %1", "Deck %1"))
        current = old.replace(b"<source>Deck %1", b"<source>Deck %2")
        self.check(current, old)

    def test_distinct_disambiguation(self):
        old = document(
            message("%1", "broken", comment="A"),
            message("%1", "%1", comment="B"),
        )
        current = old.replace(b"<translation>%1", b"<translation>broken")
        output = self.check(current, old)
        self.assertEqual(output.count("missing: %1"), 1)

    def test_duplicate_identity_is_not_overwritten(self):
        valid = message("Deck %1", "Deck %1")
        broken = message("Deck %1", "broken")
        self.assertEqual(
            self.check(document(broken, valid)).count("missing: %1"), 1
        )
        self.assertEqual(
            self.check(document(broken, valid), document(valid)).count(
                "missing: %1"
            ),
            1,
        )
        self.check(
            document(valid, broken), document(broken, valid), fails=False
        )
        self.assertEqual(
            self.check(
                document(broken, broken, valid), document(broken, valid)
            ).count("missing: %1"),
            1,
        )

    def test_finished_plural_without_forms(self):
        broken = document(message("%n tracks", "%n", numerus=True))
        good = document(
            message("%n tracks", plural_forms("%n", "%n"), numerus=True),
        )
        self.assertIn("missing <numerusform>", self.check(broken, good))
        self.check(broken, broken, fails=False)
        empty = document(message("%n tracks", "", numerus=True))
        self.assertIn("missing <numerusform>", self.check(empty, good))

    def test_language_change_requires_rechecking_implicit_count(self):
        message_xml = message("%n", plural_forms("one", "%n"), numerus=True)
        self.check(
            document(message_xml, language="sl"),
            document(message_xml, language="en_GB"),
        )

    def test_one_universal_form_requires_count(self):
        self.check(
            document(
                message("%n item(s)", plural_forms("items"), numerus=True),
                language="ja",
            )
        )

    def test_english_exact_singular(self):
        self.check(
            document(
                message(
                    "%n item(s)",
                    plural_forms("One item", "%n items"),
                    numerus=True,
                ),
                language="en_GB",
            ),
            fails=False,
        )

    def test_arabic_exact_zero_one_two(self):
        self.check(
            document(
                message(
                    "%n item(s)",
                    plural_forms("zero", "one", "two", "%n", "%n", "%n"),
                    numerus=True,
                ),
                language="ar",
            ),
            fails=False,
        )

    def test_slovenian_singular_and_dual_are_not_exact(self):
        output = self.check(
            document(
                message(
                    "%n item(s)",
                    plural_forms("one", "two", "%n", "%n"),
                    numerus=True,
                )
            )
        )
        self.assertIn("plural form 1: missing: %n", output)
        self.assertIn("plural form 2: missing: %n", output)

    def test_french_and_brazilian_portuguese_zero_or_one(self):
        for language in ("fr", "pt", "pt_BR"):
            with self.subTest(language=language):
                self.check(
                    document(
                        message("%n", plural_forms("one", "%n"), numerus=True),
                        language=language,
                    )
                )

    def test_european_portuguese_exact_singular(self):
        self.check(
            document(
                message("%n", plural_forms("one", "%n"), numerus=True),
                language="pt_PT",
            ),
            fails=False,
        )

    def test_irish_exact_dual(self):
        self.check(
            document(
                message("%n", plural_forms("one", "two", "%n"), numerus=True),
                language="ga",
            ),
            fails=False,
        )

    def test_latvian_exact_zero(self):
        self.check(
            document(
                message("%n", plural_forms("%n", "%n", "zero"), numerus=True),
                language="lv",
            ),
            fails=False,
        )

    def test_length_variants(self):
        current = document(
            message(
                "%1",
                "<lengthvariant>%1 long</lengthvariant>"
                "<lengthvariant>%1</lengthvariant>",
            )
        )
        self.check(current, fails=False)
        output = self.check(
            current.replace(b"%1</lengthvariant>", b"short</lengthvariant>"),
            current,
        )
        self.assertIn("length variant 2: missing: %1", output)

    def test_plural_length_variants(self):
        current = document(
            message(
                "%n in %1",
                plural_forms(
                    "%n %1",
                    "<lengthvariant>%n %1 long</lengthvariant>"
                    "<lengthvariant>%n %1</lengthvariant>",
                    "%n %1",
                    "%n %1",
                ),
                numerus=True,
            )
        )
        self.check(current, fails=False)
        output = self.check(
            current.replace(b"%n %1</lengthvariant>", b"%n</lengthvariant>"),
            current,
        )
        self.assertIn("plural form 2, length variant 2: missing: %1", output)


class GitWorkflowTest(unittest.TestCase):
    def setUp(self):
        environment = patch.dict(os.environ)
        environment.start()
        self.addCleanup(environment.stop)
        for name in subprocess.check_output(
            ["git", "rev-parse", "--local-env-vars"], text=True
        ).splitlines():
            os.environ.pop(name, None)
        for name in (
            "PRE_COMMIT_FROM_REF",
            "PRE_COMMIT_TO_REF",
            "PRE_COMMIT_SOURCE",
            "PRE_COMMIT_ORIGIN",
        ):
            os.environ.pop(name, None)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        original = Path.cwd()
        os.chdir(self.root)
        self.addCleanup(os.chdir, original)
        self.git("init", "-q", "--template=")
        self.git("config", "core.hooksPath", str(self.root / "no-hooks"))
        self.git("config", "user.name", "Test")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "commit.gpgsign", "false")
        self.path = Path("res/translations/mixxx_sl.ts")
        self.path.parent.mkdir(parents=True)
        self.baseline = document(
            message("Historical %1", "broken"),
            message(
                "%n item(s)",
                plural_forms("%n", "two\n%n\nitems", "%n", "%n"),
                numerus=True,
            ),
        )
        self.path.write_bytes(self.baseline)
        self.git("add", ".")
        self.git("commit", "-qm", "test baseline")
        self.base = self.git("rev-parse", "HEAD").strip()

    def git(self, *args):
        return subprocess.check_output(["git", *args], text=True)

    def run_cli(self, *args, code=0):
        output = io.StringIO()
        with contextlib.redirect_stderr(output):
            result = main(list(args))
        self.assertEqual(result, code, output.getvalue())
        return output.getvalue()

    def test_unchanged_vs_audit(self):
        self.assertEqual(self.run_cli(str(self.path)), "")
        self.assertIn(
            "Historical %1", self.run_cli("--all", str(self.path), code=1)
        )

    def test_deletion_only_inside_multiline_plural(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        self.git("add", str(self.path))
        output = self.run_cli(str(self.path), code=1)
        self.assertIn("plural form 2: missing: %n", output)
        self.assertNotIn("Historical %1", output)

    def test_multiline_fix_passes_even_with_old_violation(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"%n\nitems")
        )
        self.assertEqual(self.run_cli(str(self.path)), "")

    def test_reference_mode_reads_requested_snapshot(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        self.git("add", str(self.path))
        self.git("commit", "-qm", "test broken form")
        tip = self.git("rev-parse", "HEAD").strip()
        self.path.write_bytes(self.baseline)
        with patch.dict(
            os.environ,
            {"PRE_COMMIT_FROM_REF": self.base, "PRE_COMMIT_TO_REF": tip},
        ):
            output = self.run_cli(str(self.path), code=1)
        self.assertIn("plural form 2: missing: %n", output)

    def test_new_language_file_and_template_exclusion(self):
        new = self.path.with_name("mixxx_en_GB.ts")
        new.write_bytes(document(message("%1", "broken"), language="en_GB"))
        template = self.path.with_name("mixxx.ts")
        template.write_bytes(new.read_bytes())
        self.git("add", ".")
        self.run_cli(str(template))
        self.assertIn("mixxx_en_GB.ts", self.run_cli(str(new), code=1))

    def test_renamed_catalogue_preserves_old_form_baseline(self):
        new = self.path.with_name("mixxx_sl_SI.ts")
        self.git("mv", str(self.path), str(new))
        self.assertEqual(self.run_cli(str(new)), "")

    def test_invalid_xml_fails(self):
        self.path.write_bytes(b"<TS><context>")
        self.run_cli(str(self.path), code=1)

    def test_invalid_refs_fail_cleanly(self):
        no_ref = "0" * 40
        for args in (
            ("--from-ref", no_ref, "--to-ref", self.base),
            ("--from-ref", "not-a-ref"),
            ("--to-ref", "not-a-ref"),
            ("--from-ref=--cached",),
            ("--to-ref=--cached",),
        ):
            with self.subTest(args=args):
                self.assertIn("Git", self.run_cli(*args, code=1))

    def test_hyphenated_catalogue_filename(self):
        new = self.path.with_name("mixxx_es-419.ts")
        new.write_bytes(document(message("%1", "broken"), language="es-419"))
        self.git("add", str(new))
        self.assertIn("missing: %1", self.run_cli(str(new), code=1))

    def test_legacy_ref_environment_and_argument_precedence(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        self.git("add", str(self.path))
        self.git("commit", "-qm", "test broken form")
        tip = self.git("rev-parse", "HEAD").strip()
        with patch.dict(
            os.environ,
            {"PRE_COMMIT_SOURCE": self.base, "PRE_COMMIT_ORIGIN": tip},
        ):
            self.assertIn("plural form 2", self.run_cli(code=1))
            self.run_cli("--from-ref", tip, "--to-ref", tip)

    def test_current_ref_environment_precedes_legacy_environment(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        self.git("add", str(self.path))
        self.git("commit", "-qm", "test broken form")
        tip = self.git("rev-parse", "HEAD").strip()
        with patch.dict(
            os.environ,
            {
                "PRE_COMMIT_FROM_REF": self.base,
                "PRE_COMMIT_TO_REF": tip,
                "PRE_COMMIT_SOURCE": tip,
                "PRE_COMMIT_ORIGIN": tip,
            },
        ):
            self.assertIn("plural form 2", self.run_cli(code=1))

    def test_diverged_refs_use_merge_base(self):
        self.git("checkout", "-qb", "feature")
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        self.git("add", str(self.path))
        self.git("commit", "-qm", "test broken form")
        self.git("checkout", "-qb", "other", self.base)
        self.path.write_bytes(
            self.baseline.replace(b"Historical %1", b"Other %1")
        )
        self.git("add", str(self.path))
        self.git("commit", "-qm", "different historical violation")
        output = self.run_cli(
            "--from-ref", "other", "--to-ref", "feature", code=1
        )
        self.assertIn("plural form 2", output)
        self.assertNotIn("Historical %1", output)

    def test_subdirectory_and_outside_repository_paths(self):
        self.path.write_bytes(
            self.baseline.replace(b"two\n%n\nitems", b"two\nitems")
        )
        os.chdir(self.path.parent)
        self.run_cli(str(self.root.parent / "outside.ts"))
        self.assertIn("plural form 2", self.run_cli(self.path.name, code=1))

    def test_deleted_catalogue(self):
        self.path.unlink()
        self.git("add", "-u")
        self.run_cli(str(self.path))


if __name__ == "__main__":
    unittest.main()
