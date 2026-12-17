"""Element.name, Element.attributes() and Element.remove_attribute(), with the unknown (data-*) attributes."""

import novasvg

HEAD = '<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">'


def _doc(body):
    return novasvg.Document.load_data(HEAD + body + "</svg>")


def _pixel(doc, x=5, y=5):
    return tuple(int(v) for v in doc.render_to_image(40, 20).numpy()[y, x])


def test_name():
    doc = _doc("<rect id='r' width='4' height='4'/><linearGradient id='g'/><a id='a'><circle id='c' r='2'/></a>")
    assert doc.query_selector_all("#r")[0].name == "rect"
    assert doc.query_selector_all("#g")[0].name == "linearGradient"
    assert doc.query_selector_all("#c")[0].name == "circle"
    assert doc.query_selector_all("#a")[0].name == "a"
    assert novasvg.Element().name == ""


def test_attributes_known_then_custom_sorted():
    doc = _doc("<rect id='r' x='1' data-z='9' width='4' data-a='1' fill='red' height='4'/>")
    attrs = doc.query_selector_all("#r")[0].attributes()
    assert [(a.name, a.value) for a in attrs] == [
        ("id", "r"), ("x", "1"), ("width", "4"), ("fill", "red"), ("height", "4"),
        ("data-a", "1"), ("data-z", "9"),
    ]


def test_attributes_are_a_copy_and_the_cascaded_value():
    doc = _doc("<style>rect { fill: blue }</style><rect id='r' style='stroke:green' fill='red' width='4' height='4'/>")
    rect = doc.query_selector_all("#r")[0]
    values = {a.name: a.value for a in rect.attributes()}
    assert values["fill"] == "blue"
    assert values["stroke"] == "green"
    assert "style" not in values
    before = rect.attributes()
    rect.set_attribute("x", "3")
    assert "x" not in [a.name for a in before]
    assert ("x", "3") in [(a.name, a.value) for a in rect.attributes()]


def test_custom_attributes_are_read_and_written():
    doc = _doc("<rect id='r' data-k='1' width='4' height='4'/>")
    rect = doc.query_selector_all("#r")[0]
    assert rect.has_attribute("data-k")
    assert rect.attribute("data-k").value == "1"
    rect.set_attribute("data-k", "2")
    rect.set_attribute("data-new", "x")
    assert rect.attribute("data-k").value == "2"
    assert [r.attribute("id").value for r in doc.query_selector_all("[data-new='x']")] == ["r"]
    assert not rect.has_attribute("data-absent")


def test_remove_custom_attribute():
    doc = _doc("<rect id='r' data-k='1' width='4' height='4'/>")
    rect = doc.query_selector_all("#r")[0]
    rect.remove_attribute("data-k")
    assert not rect.has_attribute("data-k")
    assert rect.attribute("data-k").value == ""
    rect.remove_attribute("data-k")  # nothing to remove: no error


def test_remove_attribute_puts_the_default_back():
    doc = _doc("<rect id='r' width='40' height='20' fill='red'/>")
    assert _pixel(doc)[:3] == (255, 0, 0)
    rect = doc.query_selector_all("#r")[0]
    rect.remove_attribute("fill")
    assert not rect.has_attribute("fill")
    assert _pixel(doc)[:3] == (0, 0, 0)  # the default fill is black


def test_remove_attribute_takes_a_stylesheet_value_too():
    doc = _doc("<style>rect { fill: blue }</style><rect id='r' width='40' height='20' fill='red'/>")
    assert _pixel(doc)[:3] == (0, 0, 255)
    doc.query_selector_all("#r")[0].remove_attribute("fill")
    assert _pixel(doc)[:3] == (0, 0, 0)


def test_remove_attribute_resets_a_length():
    doc = _doc("<rect id='r' width='40' height='20' rx='10'/>")
    assert _pixel(doc, 0, 0)[3] == 0  # a rounded corner is transparent
    doc.query_selector_all("#r")[0].remove_attribute("rx")
    assert _pixel(doc, 0, 0)[3] == 255


def test_null_element_is_safe():
    null = novasvg.Element()
    assert null.attributes() == []
    null.remove_attribute("fill")


def test_set_attribute_style_applies_its_declarations():
    doc = _doc("<rect id='r' width='40' height='20'/>")
    rect = doc.query_selector_all("#r")[0]
    rect.set_attribute("style", "fill: red; stroke: green")
    assert rect.attribute("fill").value == "red"
    assert rect.attribute("stroke").value == "green"
    assert _pixel(doc)[:3] == (255, 0, 0)


def test_handles_keep_the_document_alive():
    import gc

    def handles():
        doc = _doc("<g id='g'><rect id='r' width='4' height='4'/></g>")
        return (doc.query_selector_all("#r")[0], doc.element_by_id("g"), doc.document_element(), doc.element_from_point(2, 2))

    rect, group, root, hit = handles()
    gc.collect()
    child = group.children()[0].to_element()
    assert (rect.name, group.name, root.name, hit.name, child.name) == ("rect", "g", "svg", "rect", "rect")
    assert rect.parent_element().name == "g"
    del rect, group, root, hit, child
    gc.collect()


def test_attribute_is_a_live_handle():
    doc = _doc("<circle id='c' cx='5' r='2' data-on='yes' data-n='x7'/>")
    circle = doc.query_selector_all("#c")[0]
    cx = circle.attribute("cx")
    assert cx and cx.name == "cx" and cx.value == "5"
    assert cx.as_int() == 5 and cx.as_double() == 5.0
    circle.set_attribute("cx", "9")
    assert cx.value == "9"  # not a copy
    cx.value = "12"
    assert circle.attribute("cx").value == "12"
    assert circle.attribute("data-on").as_bool()
    assert circle.attribute("data-n").as_int(-1) == -1
    assert circle.attribute("data-absent").as_double(3.5) == 3.5
    assert cx.remove() and cx.is_null() and not cx and cx.value == ""
    assert not cx.remove()
    cx.value = "4"  # a null handle adds the attribute
    assert circle.has_attribute("cx") and circle.attribute("cx").value == "4"
    absent = circle.attribute("cy")
    assert absent.is_null() and absent.name == "cy" and absent == circle.attribute("cy") and absent != cx
    assert circle.set_attribute("r", "3").value == "3"
    assert novasvg.Attribute().is_null()
    assert novasvg.Element().attribute("x").is_null()


def test_attribute_handle_keeps_the_document_alive():
    import gc

    def handle():
        return _doc("<rect id='r' width='4' height='4'/>").query_selector_all("#r")[0].attribute("width")

    width = handle()
    gc.collect()
    assert width.value == "4"
    width.value = "7"
    assert width.as_int() == 7


def test_navigation():
    doc = _doc("<g id='g'><rect id='a'/><circle id='b'/><rect id='c'/></g>"
               "<text id='t'>one<tspan id='s'>two</tspan>three</text><g id='empty'/>")
    group = doc.element_by_id("g")
    assert group.first_child().to_element().attribute("id").value == "a"
    assert group.last_child().to_element().attribute("id").value == "c"

    walked, child = "", group.first_child()
    while child:
        walked += child.to_element().attribute("id").value
        child = child.next_sibling()
    assert walked == "abc"
    walked, child = "", group.last_child()
    while child:
        walked += child.to_element().attribute("id").value
        child = child.previous_sibling()
    assert walked == "cba"

    assert group.child("circle").attribute("id").value == "b"
    assert group.child("rect").attribute("id").value == "a"
    assert not group.child("ellipse")
    assert doc.document_element().child("g").attribute("id").value == "g"

    one = doc.element_by_id("t").first_child()
    assert one.is_text_node()
    assert one.next_sibling().to_element().attribute("id").value == "s"
    assert one.next_sibling().next_sibling().is_text_node()
    assert not one.next_sibling().next_sibling().next_sibling()
    assert not one.previous_sibling()
    assert not doc.element_by_id("empty").first_child()
    assert not novasvg.Element().next_sibling() and not novasvg.Element().first_child()


def test_unknown_elements_stay_in_the_tree():
    doc = _doc("<title>T</title>"
               "<metadata id='m' x:k='v' style='a:b'>hi<rdf:RDF><inner a='1'/></rdf:RDF></metadata>"
               "<g id='g'><desc>d</desc><rect id='r' width='40' height='20' fill='red'/></g>")
    root = doc.document_element()
    assert root.first_child().to_element().name == "title"
    metadata = root.child("metadata")
    assert metadata.name == "metadata"
    assert [(a.name, a.value) for a in metadata.attributes()] == [("id", "m"), ("style", "a:b"), ("x:k", "v")]
    assert metadata.first_child().to_text_node().data() == "hi"
    rdf = metadata.first_child().next_sibling().to_element()
    assert rdf.name == "rdf:RDF" and rdf.child("inner").attribute("a").as_int() == 1
    assert len(doc.query_selector_all("metadata")) == 1 and len(doc.query_selector_all("g > *")) == 2
    assert doc.element_by_id("m").name == "metadata"
    assert _pixel(doc)[:3] == (255, 0, 0)


def test_spelling_of_a_and_prefixed_attributes():
    doc = _doc("<g id='g'/><a id='a' xlink:href='#g'><text id='t' xml:space='preserve'>x</text></a>"
               "<use id='u1' xlink:href='#g'/><use id='u2' href='#g'/>")
    names = lambda i: [(a.name, a.value) for a in doc.element_by_id(i).attributes()]
    assert doc.element_by_id("a").name == "a" and doc.element_by_id("g").name == "g"
    assert names("a") == [("id", "a"), ("xlink:href", "#g")]
    assert names("u2") == [("id", "u2"), ("href", "#g")]
    assert names("t") == [("id", "t"), ("xml:space", "preserve")]
    assert doc.element_by_id("u1").attribute("href").value == "#g"
    assert len(doc.query_selector_all("a")) == 1 and len(doc.query_selector_all("g")) == 1
    assert doc.element_by_id("u2").children() == [] and not doc.element_by_id("u2").first_child()
    assert len(doc.query_selector_all("#g")) == 1


def test_to_svg_round_trip_of_the_sample_files():
    """Loading what to_svg() wrote draws the same, and writing that gives the same text."""
    import glob
    import os
    import numpy as np

    data = os.path.join(os.path.dirname(__file__), "..", "..", "data")
    files = sorted(glob.glob(os.path.join(data, "*.svg")))
    assert files
    for path in files:
        doc = novasvg.Document.load_file(path)
        size = (min(max(int(doc.width) or 100, 8), 400), min(max(int(doc.height) or 100, 8), 400))
        text = doc.to_svg()
        again = novasvg.Document.load_data(text)
        assert again is not None, path
        assert again.to_svg() == text, path
        assert np.array_equal(doc.render_to_image(*size).numpy(), again.render_to_image(*size).numpy()), path


def test_to_svg_and_save_svg(tmp_path):
    doc = _doc("<style>rect { fill: blue }</style><g id='g'><rect id='r' width='40' height='20' style='stroke:green'/></g>")
    assert doc.to_svg("") == (
        '<svg width="40" height="20" xmlns="http://www.w3.org/2000/svg"><style><![CDATA[rect { fill: blue }]]></style>'
        '<g id="g"><rect id="r" width="40" height="20" style="stroke:green"/></g></svg>')
    assert doc.element_by_id("r").to_svg("") == '<rect id="r" width="40" height="20" stroke="green" fill="blue"/>'
    assert novasvg.Element().to_svg() == ""
    path = tmp_path / "out.svg"
    assert doc.save_svg(str(path))
    assert novasvg.Document.load_file(str(path)).to_svg() == doc.to_svg()
    assert not doc.save_svg(str(tmp_path / "missing" / "out.svg"))
