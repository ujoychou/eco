/*******************************************************************************
@ name
test of eco::xml: a well-formed text is parsed to the right tree, and any other
text is an error with the right position.

@ note
build it with -fsanitize=address,undefined to check the memory: the texts are in
heap blocks of the exact size.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/xml.hpp>
#include "markup_test.hpp"
#include <cmath>


using markup_test::str;
namespace {
////////////////////////////////////////////////////////////////////////////////
// <a x="1">t<b/></a> -> a(x=1)['t' b[]]
void dump(eco::xml::node n, std::string& out)
{
    if (n.is_text())
    {
        out += "'" + str(n.text()) + "'";
        return;
    }
    out += str(n.name());
    if (n.first_attr())
    {
        out += '(';
        for (eco::xml::attribute a = n.first_attr(); a; a = a.next())
        {
            // all the texts end with '\0'.
            EXPECT_EQ(strlen(a.name().c_str()), a.name().size());
            EXPECT_EQ(strlen(a.value().c_str()), a.value().size());
            out += str(a.name()) + "=" + str(a.value());
            if (a.next()) { out += ' '; }
        }
        out += ')';
    }
    out += '[';
    if (!n.first_child() && n.text().size() > 0)
    {
        EXPECT_EQ(strlen(n.text().c_str()), n.text().size());
        out += "'" + str(n.text()) + "'";
    }
    for (eco::xml::node c = n.first_child(); c; c = c.next_sibling())
    {
        EXPECT_EQ(str(c.parent().name()), str(n.name()));
        dump(c, out);
        if (c.next_sibling()) { out += ' '; }
    }
    out += ']';
}

std::string parse(const std::string& text,
    eco::xml::parse_flag flag = eco::xml::parse_flag::none)
{
    cast_test::exact_text t(text);
    eco::xml::document doc;
    eco::parse_result r = doc.parse(t.data(), t.size(), flag);
    EXPECT_EQ(r.ok(), !doc.root().null());
    if (!r) { return r.text(); }
    std::string out;
    dump(doc.root(), out);
    return out;
}
////////////////////////////////////////////////////////////////////////////////
} // namespace


////////////////////////////////////////////////////////////////////////////////
TEST(xml, elements_and_attributes)
{
    EXPECT_EQ(parse("<a/>"), "a[]");
    EXPECT_EQ(parse("<a></a>"), "a[]");
    EXPECT_EQ(parse("<a ></a >"), "a[]");
    EXPECT_EQ(parse("<a x=\"1\" y = '2'\n z=\"\"/>"), "a(x=1 y=2 z=)[]");
    EXPECT_EQ(parse("<a><b/><c>1</c><b/></a>"), "a[b[] c['1'] b[]]");
    EXPECT_EQ(parse("<a.b-c:_1/>"), "a.b-c:_1[]");
    EXPECT_EQ(parse("<根 属性=\"值\">文</根>"), "根(属性=值)['文']");
    EXPECT_EQ(parse("<a x='\"' y=\"'>\"/>"), "a(x=\" y='>)[]");
}

TEST(xml, text)
{
    // blank texts are skipped, the others are not changed.
    EXPECT_EQ(parse("<a>\n  <b> 1 </b>\n</a>"), "a[b[' 1 ']]");
    EXPECT_EQ(parse("<a> </a>"), "a[]");
    EXPECT_EQ(parse("<a> <b/> </a>", eco::xml::parse_flag::keep_blank),
        "a[' ' b[] ' ']");
    // text and elements.
    EXPECT_EQ(parse("<a>1<b/>2<c/>3</a>"), "a['1' b[] '2' c[] '3']");
    EXPECT_EQ(parse("<a><b/>2</a>"), "a[b[] '2']");
    // comments, CDATA and references don't split a text.
    EXPECT_EQ(parse("<a>1<!--x-->2<?p x?>3<![CDATA[<4>]]>&#53;</a>"),
        "a['123<4>5']");
    EXPECT_EQ(parse("<a>1<!----> <!-- -->2</a>"), "a['1 2']");
    EXPECT_EQ(parse("<a><![CDATA[ ]]></a>"), "a[' ']");
    EXPECT_EQ(parse("<a><![CDATA[]]]]></a>"), "a[']]']");
    EXPECT_EQ(parse("<a>]] ]&gt;</a>"), "a[']] ]>']");
    // line breaks.
    EXPECT_EQ(parse("<a>1\r\n2\r3\n</a>"), "a['1\n2\n3\n']");
    EXPECT_EQ(parse("<a x='1\r\n2\t3'/>"), "a(x=1 2 3)[]");
    EXPECT_EQ(parse("<a x='&#10;&#13;'/>"), "a(x=\n\r)[]");
}

TEST(xml, references)
{
    EXPECT_EQ(parse("<a>&lt;&gt;&amp;&quot;&apos;</a>"), "a['<>&\"'']");
    EXPECT_EQ(parse("<a>&#x4E2D;&#x4e2d;&#20013;&#x1F600;</a>"),
        "a['中中中😀']");
    EXPECT_EQ(parse("<a x='1&amp;2&lt;3'/>"), "a(x=1&2<3)[]");
    EXPECT_EQ(parse("<a>&#32;</a>"), "a[' ']");
    EXPECT_EQ(parse("<a>&amp;lt;</a>"), "a['&lt;']");

    const char* bad = "line 1, column 4: character reference is not a valid "
        "character";
    EXPECT_EQ(parse("<a>&#0;</a>"), bad);
    EXPECT_EQ(parse("<a>&#8;</a>"), bad);
    EXPECT_EQ(parse("<a>&#xD800;</a>"), bad);
    EXPECT_EQ(parse("<a>&#xFFFF;</a>"), bad);
    EXPECT_EQ(parse("<a>&#x110000;</a>"), bad);
    EXPECT_EQ(parse("<a>&#99999999999999999999;</a>"), bad);
}

TEST(xml, prolog)
{
    EXPECT_EQ(parse("\xEF\xBB\xBF<?xml version=\"1.0\"?><a/>"), "a[]");
    EXPECT_EQ(parse("<?xml version='1.0' encoding='UTF-8' standalone='no' ?>\n"
        "<!-- c --><?pi?>\n<!DOCTYPE a PUBLIC 'x' \"y>\" >\n<a/>\n<!-- e -->\n"),
        "a[]");
    EXPECT_EQ(parse("<!DOCTYPE a><a/>"), "a[]");
    EXPECT_EQ(parse("<?xml-style x?><a/>"), "a[]");
}

////////////////////////////////////////////////////////////////////////////////
TEST(xml, errors)
{
    const char* const cases[][2] =
    {
        { "", "line 1, column 1: root element is missing" },
        { " \n ", "line 2, column 2: root element is missing" },
        { "x", "line 1, column 1: text is not allowed outside of the root "
            "element" },
        { "<a/><b/>", "line 1, column 5: content is not allowed behind the "
            "root element" },
        { "<a>", "line 1, column 4: element is not closed" },
        { "<a", "line 1, column 3: unexpected end of the text" },
        { "<a>\n<b></a>", "line 2, column 6: end tag doesn't match the start "
            "tag" },
        { "<a></ab>", "line 1, column 6: end tag doesn't match the start tag" },
        { "<ab></a>", "line 1, column 7: end tag doesn't match the start tag" },
        { "<a></a x>", "line 1, column 8: '>' is expected" },
        { "<1/>", "line 1, column 2: invalid name of element" },
        { "<a><", "line 1, column 5: unexpected end of the text" },
        { "<a><!x></a>", "line 1, column 4: comment or CDATA is expected "
            "behind '<!'" },
        // attributes
        { "<a x=1/>", "line 1, column 6: attribute value must be quoted" },
        { "<a x/>", "line 1, column 5: '=' is expected behind the attribute" },
        { "<a x='1'y='2'/>", "line 1, column 10: whitespace is expected in "
            "front of the attribute" },
        { "<a x='1' y='2' x='3'/>", "line 1, column 16: attribute is "
            "repeated" },
        { "<a x='1/>", "line 1, column 6: attribute value is not closed" },
        { "<a x='<'/>", "line 1, column 7: '<' in an attribute must be written "
            "as '&lt;'" },
        { "<a / >", "line 1, column 5: '/>' is expected" },
        // text
        { "<a>1 & 2</a>", "line 1, column 6: unknown entity, '&' must be "
            "written as '&amp;'" },
        { "<a>&nbsp;</a>", "line 1, column 4: unknown entity, '&' must be "
            "written as '&amp;'" },
        { "<a>&#;</a>", "line 1, column 4: invalid character reference" },
        { "<a>&#x4G;</a>", "line 1, column 4: invalid character reference" },
        { "<a>]]></a>", "line 1, column 4: ']]>' in text must be written as "
            "']]&gt;'" },
        { "<a>中\x01</a>", "line 1, column 5: invalid control character" },
        { "<a>\r\n中\xFF</a>", "line 2, column 2: invalid utf-8" },
        { "<a>\xC0\x80</a>", "line 1, column 4: invalid utf-8" },
        { "<a>\xED\xA0\x80</a>", "line 1, column 4: invalid utf-8" },
        { "<a>\xEF\xBF\xBF</a>", "line 1, column 4: invalid character" },
        // comment, CDATA, processing instruction
        { "<a><!-- -- --></a>", "line 1, column 9: '--' is not allowed in a "
            "comment" },
        { "<a><!-- ", "line 1, column 4: comment is not closed" },
        { "<a><![CDATA[ ]]", "line 1, column 4: CDATA is not closed" },
        { "<a><?p ", "line 1, column 4: processing instruction is not "
            "closed" },
        // prolog
        { " <?xml version='1.0'?><a/>", "line 1, column 2: xml declaration "
            "must be at the start of the text" },
        { "<?xml encoding='utf-8'?><a/>", "line 1, column 6: xml version must "
            "be 1.x" },
        { "<?xml version='1.0' encoding='gbk'?><a/>", "line 1, column 20: "
            "encoding is not supported, use utf-8" },
        { "<!DOCTYPE a [<!ENTITY x 'y'>]><a/>", "line 1, column 13: internal "
            "subset of DOCTYPE is not supported" },
        { "\xFF\xFE<", "line 1, column 1: utf-16 is not supported, use utf-8" },
    };
    for (const auto& c : cases) { EXPECT_EQ(parse(c[0]), c[1]) << c[0]; }
    // '\0' is invalid too.
    EXPECT_EQ(parse(std::string("<a>\0</a>", 8)),
        "line 1, column 4: invalid control character");
}

////////////////////////////////////////////////////////////////////////////////
TEST(xml, repeated_attribute_in_many)
{
    std::string text = "<a";
    for (int i = 0; i < 1000; ++i)
    {
        text += " x" + std::to_string(i) + "=''";
    }
    EXPECT_EQ(parse(text + "/>").substr(0, 8), "a(x0= x1");
    EXPECT_EQ(parse(text + "\n x500=''/>"),
        "line 2, column 2: attribute is repeated");
}

TEST(xml, deep_tree)
{
    // the parser isn't recursive.
    std::string text;
    const int depth = 200000;
    for (int i = 0; i < depth; ++i) { text += "<a>"; }
    for (int i = 0; i < depth; ++i) { text += "</a>"; }
    eco::xml::document doc;
    ASSERT_TRUE(doc.parse(text.data(), text.size()).ok());
    int count = 0;
    for (eco::xml::node n = doc.root(); n; n = n.first_child()) { ++count; }
    EXPECT_EQ(count, depth);
}

TEST(xml, read_config)
{
    eco::xml::document doc;
    ASSERT_TRUE(doc.parse("<root><log level='info'><async>True</async>"
        "<size>0x10</size></log><sink id='1'/>text<sink id='2'/><x/>"
        "<sink id='-3'/></root>").ok());
    const eco::xml::node root = doc.root();
    EXPECT_EQ(str(root.child("log").attr("level").value()), "info");
    EXPECT_TRUE(root.child("log").child("async").as<bool>());
    EXPECT_EQ(root.child("log").child("size").as<int>(), 16);
    // a missing node is safe.
    const eco::xml::node none = root.child("none").child("none");
    EXPECT_TRUE(none.null());
    EXPECT_EQ(none.attr("x").as<int>(7), 7);
    EXPECT_EQ(str(none.text()), "");
    EXPECT_EQ(none.name().size(), 0u);
    // the elements with the same name.
    int sum = 0;
    for (eco::xml::node n = root.child("sink"); n; n = n.next_same())
    {
        sum += n.attr("id").as<int>();
    }
    EXPECT_EQ(sum, 0);
    // child elements only.
    std::string names;
    for (eco::xml::node n : root) { names += str(n.name()) + ";"; }
    EXPECT_EQ(names, "log;sink;sink;x;sink;");
}

TEST(xml, document_reuse_and_move)
{
    eco::xml::document doc;
    ASSERT_TRUE(doc.parse("<a>1</a>").ok());
    EXPECT_FALSE(doc.parse("<a>").ok());
    EXPECT_TRUE(doc.root().null());
    const std::string big = "<b>" + std::string(100000, 'x') + "</b>";
    ASSERT_TRUE(doc.parse(big.data(), big.size()).ok());
    eco::xml::document other(std::move(doc));
    EXPECT_TRUE(doc.root().null());
    EXPECT_EQ(other.root().text().size(), 100000u);
    doc = std::move(other);
    EXPECT_EQ(doc.root().text().size(), 100000u);
    EXPECT_EQ(doc.load_file("/none/none.xml").text(), "file can't be read");
}

#ifdef ECO_TEST_CONFIG_DIR
TEST(xml, eco_config_files)
{
    const std::string dir = ECO_TEST_CONFIG_DIR;
    for (const char* name : { "/eco.xml", "/eco.sys.xml", "/eco_new.xml",
        "/locale/zh-cn/error.xml", "/locale/en-us/error.xml" })
    {
        eco::xml::document doc;
        EXPECT_EQ(doc.load_file((dir + name).c_str()).text(), "") << name;
    }
    eco::xml::document doc;
    ASSERT_TRUE(doc.load_file((dir + "/eco_new.xml").c_str()).ok());
    EXPECT_EQ(str(doc.root().child("logger").child("format").attr("mode")
        .value()), "msg::;req--;rsp==;pub<<;sub>>;");
}
#endif


////////////////////////////////////////////////////////////////////////////////
// any text is parsed or rejected, without reading out of the text.
TEST(xml, truncated_and_random_text)
{
    const std::vector<std::string> seeds =
    {
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n<!DOCTYPE r SYSTEM 'x'>"
        "<r a=\"1\" b='&lt;2'>\n <!-- c --><i k=\"中\">t&amp;u</i>"
        "<![CDATA[ <x> ]]> v <?pi d?><j/></r>\n<!-- e -->",
        "<根 属=\"&#x4e2d;\"><a><b><c/></b>]]</a>  </根>",
    };
    const std::vector<std::string> tokens =
    {
        "<", ">", "/", "&", ";", "\"", "'", "=", " ", "\n", "\r", "<!--", "-->",
        "<![CDATA[", "]]>", "<?", "?>", "<a>", "</a>", "&#", "&#x1F600;",
        "\xE4", "\xB8\xAD", "中", "\x01", "x='1' ",
    };
    markup_test::fuzz(seeds, tokens,
        [](const std::string& text) { return parse(text); });
}


////////////////////////////////////////////////////////////////////////////////
TEST(markup, text_to)
{
    using eco::string_view;
    bool b = false;
    EXPECT_TRUE(eco::text_to(string_view("true"), b) && b);
    EXPECT_TRUE(eco::text_to(string_view("OFF"), b) && !b);
    EXPECT_TRUE(eco::text_to(string_view("Yes"), b) && b);
    EXPECT_TRUE(eco::text_to(string_view("0"), b) && !b);
    b = true;
    EXPECT_FALSE(eco::text_to(string_view("tru"), b));
    EXPECT_FALSE(eco::text_to(string_view(""), b));
    EXPECT_TRUE(b);

    int8_t i8 = 5;
    EXPECT_TRUE(eco::text_to(string_view("-128"), i8) && i8 == -128);
    EXPECT_FALSE(eco::text_to(string_view("128"), i8));
    EXPECT_EQ(i8, -128);
    uint16_t u16 = 0;
    EXPECT_TRUE(eco::text_to(string_view("65535"), u16) && u16 == 65535);
    EXPECT_FALSE(eco::text_to(string_view("65536"), u16));
    EXPECT_FALSE(eco::text_to(string_view("-1"), u16));
    int i = 0;
    EXPECT_TRUE(eco::text_to(string_view("017"), i) && i == 17);
    EXPECT_TRUE(eco::text_to(string_view("0o17"), i) && i == 15);
    EXPECT_TRUE(eco::text_to(string_view("0xfF"), i) && i == 255);
    EXPECT_FALSE(eco::text_to(string_view("0x-1"), i));
    EXPECT_FALSE(eco::text_to(string_view("0x"), i));
    EXPECT_FALSE(eco::text_to(string_view("12a"), i));
    EXPECT_FALSE(eco::text_to(string_view("15M"), i));
    uint64_t u64 = 0;
    EXPECT_TRUE(eco::text_to(string_view("18446744073709551615"), u64));
    EXPECT_EQ(u64, UINT64_MAX);
    EXPECT_FALSE(eco::text_to(string_view("18446744073709551616"), u64));

    double d = 0;
    EXPECT_TRUE(eco::text_to(string_view("-1.5e3"), d) && d == -1500);
    EXPECT_TRUE(eco::text_to(string_view("-.inf"), d) && d < 0);
    EXPECT_TRUE(std::isinf(d));
    EXPECT_TRUE(eco::text_to(string_view(".NaN"), d) && std::isnan(d));
    EXPECT_FALSE(eco::text_to(string_view("1.5x"), d));
    std::string s;
    EXPECT_TRUE(eco::text_to(string_view("abc", 2), s) && s == "ab");
}
