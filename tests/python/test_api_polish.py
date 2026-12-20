"""First-match query, `scale`, and names taken as string_view (no string made to look an attribute up)."""

import novasvg
import pytest

SVG = (
    "<svg xmlns='http://www.w3.org/2000/svg' width='100.5' height='40'>"
    "<rect id='a' class='k' width='5' height='5' data-x='1'/><rect id='b' class='k' width='9' height='9'/></svg>"
)


@pytest.fixture
def doc():
    return novasvg.Document.load_data(SVG)


def test_query_selector_is_the_first_match(doc):
    assert doc.query_selector(".k").attribute("id").value == "a"
    assert [e.attribute("id").value for e in doc.query_selector_all(".k")] == ["a", "b"]


def test_query_selector_is_null_when_nothing_matches_or_the_selector_is_bad(doc):
    assert doc.query_selector(".nothing").is_null()
    assert doc.query_selector("[[").is_null()


def test_scale_rounds_the_size_up_like_every_other_size(doc):
    assert doc.render_to_image().width == 101
    assert doc.render_to_image(scale=1.5).width == 151  # int(100.5 * 1.5) would say 150
    assert doc.render_to_image(scale=1.5).height == 60
    assert doc.render_to_image(scale=0).width == 101  # not positive: 1
    assert doc.render_to_image(width=200, scale=3).width == 200  # a given side wins


def test_scale_on_an_element(doc):
    rect = doc.element_by_id("b")
    assert rect.render_to_image(scale=2).width == 18


def test_a_custom_attribute_is_found_set_and_removed_by_name(doc):
    rect = doc.element_by_id("a")
    assert rect.has_attribute("data-x") and rect.attribute("data-x").value == "1"
    rect.set_attribute("data-x", "2")  # an update of an existing key
    assert rect.attribute("data-x").value == "2"
    rect.set_attribute("data-y", "3")  # a new key
    assert rect.attribute("data-y").value == "3"
    assert rect.remove_attribute("data-x") and not rect.has_attribute("data-x")
    assert not rect.remove_attribute("data-x")
    assert rect.child("nothing").is_null()
