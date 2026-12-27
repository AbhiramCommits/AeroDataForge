import sqlite3

import check_against_source
import diff_report


def test_navaids_and_airways_that_share_an_identifier_stay_apart():
    connection = sqlite3.connect(":memory:")
    connection.executescript(
        """
        CREATE TABLE navaids (id INTEGER, ident TEXT, type TEXT, city TEXT);
        INSERT INTO navaids VALUES (1, 'ADK', 'NDB/DME', 'ADAK'), (2, 'ADK', 'TACAN', 'ADAK');
        CREATE TABLE airways (id INTEGER, designator TEXT, region TEXT);
        INSERT INTO airways VALUES (1, 'V1', ''), (2, 'V1', 'H');
        CREATE TABLE airway_fixes (airway_id INTEGER, seq INTEGER, ident TEXT, lat REAL, lon REAL);
        INSERT INTO airway_fixes VALUES (1, 1, 'CRE', 33.8, -78.7), (2, 1, 'ITO', 19.7, -155.0);
        """
    )
    assert diff_report.read_keys(connection, "navaids") == {"ADK/NDB/DME/ADAK", "ADK/TACAN/ADAK"}
    airways = diff_report.read_rows(connection, "airways")
    assert set(airways) == {"V1", "V1/H"}
    assert "ITO" in airways["V1/H"]["fixes"] and "CRE" not in airways["V1/H"]["fixes"]


def test_a_release_without_a_fixes_table_has_no_fix_keys():
    assert diff_report.read_keys(sqlite3.connect(":memory:"), "fixes") == set()


def test_compare_counts_agreement_and_blanks():
    fields = {"wind": (lambda row: row["wind"], lambda row: check_against_source.number(row["w"]), 1)}
    result = check_against_source.compare(
        {"A": {"wind": 10}, "B": {"wind": None}, "C": {"wind": 5}, "D": {"wind": 1}},
        {"A": {"w": "11"}, "B": {"w": ""}, "C": {"w": "9"}, "E": {"w": "1"}}, fields)
    assert result["fields"]["wind"] == {"agree": 1, "both_blank": 1, "differ": 1}
    assert result["in_both"] == 3
    assert result["only_in_release"] == result["only_in_reference"] == 1
