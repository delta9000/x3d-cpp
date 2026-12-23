import pytest

from scripts import changelog

BASE = "# Changelog\n\n## [Unreleased]\n\n### Added\n\n- Old.\n\n## [0.1.0]\n\n### Fixed\n\n- Older.\n"


def test_committed_entries_parse():
    changelog.main(["check"])


def test_fold_puts_entries_in_the_unreleased_section():
    entry = changelog.parse("### Added\n\n- New,\n  on two lines.\n\n### Fixed\n\n- Bug.\n")
    assert changelog.fold(BASE, [entry]) == (
        "# Changelog\n\n## [Unreleased]\n\n### Added\n\n- New,\n  on two lines.\n- Old.\n\n"
        "### Fixed\n\n- Bug.\n\n## [0.1.0]\n\n### Fixed\n\n- Older.\n")


def test_fold_puts_entries_above_the_area_headings():
    entry = changelog.parse("### Added\n\n- New.\n")
    base = BASE.replace("- Old.", "#### Area\n\n- Old.")
    assert "### Added\n\n- New.\n\n#### Area\n\n- Old.\n" in changelog.fold(base, [entry])


@pytest.mark.parametrize("text", ["- No heading.\n", "### Fxed\n\n- Typo.\n", "### Fixed\n\nNo bullet.\n",
                                  "### Fixed\n\n- A.\n\n### Fixed\n\n- B.\n"])
def test_malformed_entries_are_refused(text):
    with pytest.raises(ValueError):
        changelog.parse(text)
