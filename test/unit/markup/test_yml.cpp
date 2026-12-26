/*******************************************************************************
@ name
test of eco::yml: a text of the subset is parsed to the right tree, and any
other text is an error with the right position.

@ note
build it with -fsanitize=address,undefined to check the memory: the texts are in
heap blocks of the exact size.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/yml.hpp>
#include "markup_test.hpp"


using markup_test::str;
namespace {
////////////////////////////////////////////////////////////////////////////////
// {a: [1, "x"], b: } -> {a:[1 x] b:~}
void dump(eco::yml::node n, std::string& out, int depth = 0)
{
    // aliases of aliases can be a very large tree.
    if (depth > 300 || out.size() > 100000) { return; }
    if (n.is_map() || n.is_seq())
    {
        uint32_t count = 0;
        out += n.is_map() ? '{' : '[';
        for (eco::yml::node c : n)
        {
            if (count++ > 0) { out += ' '; }
            if (n.is_map()) { out += str(c.key()) + ":"; }
            dump(c, out, depth + 1);
        }
        EXPECT_EQ(count, n.size());
        out += n.is_map() ? '}' : ']';
        return;
    }
    if (n.is_null())
    {
        out += '~';
        return;
    }
    // all the texts end with '\0'.
    EXPECT_EQ(n.text().c_str()[n.text().size()], '\0');
    out += str(n.text());
}

std::string parse(const std::string& text)
{
    cast_test::exact_text t(text);
    eco::yml::document doc;
    eco::parse_result r = doc.parse(t.data(), t.size());
    EXPECT_EQ(r.ok(), !doc.root().null());
    if (!r) { return r.text(); }
    std::string out;
    dump(doc.root(), out);
    return out;
}
////////////////////////////////////////////////////////////////////////////////
} // namespace


////////////////////////////////////////////////////////////////////////////////
TEST(yml, block_collections)
{
    EXPECT_EQ(parse(""), "~");
    EXPECT_EQ(parse("# only\n\n# comments"), "~");
    EXPECT_EQ(parse("a: 1\nb: 2"), "{a:1 b:2}");
    EXPECT_EQ(parse("a:\n  b:\n    c: 1\n  d: 2\ne: 3\n"),
        "{a:{b:{c:1} d:2} e:3}");
    EXPECT_EQ(parse("- 1\n-\n- - 2\n  - 3\n- a: 4\n  b: 5\n"),
        "[1 ~ [2 3] {a:4 b:5}]");
    // a sequence can be at the same column as its key.
    EXPECT_EQ(parse("a:\n- 1\n- 2\nb:\n  - 3\n"), "{a:[1 2] b:[3]}");
    EXPECT_EQ(parse("- a:\n  - 1\n  b: 2\n"), "[{a:[1] b:2}]");
    EXPECT_EQ(parse("a:\nb: ~\nc: null\nd: ''"), "{a:~ b:~ c:~ d:}");
    EXPECT_EQ(parse("---\na: 1\n...\n"), "{a:1}");
    EXPECT_EQ(parse("--- text"), "text");
    EXPECT_EQ(parse("\xEF\xBB\xBF" "a: 1\r\nb:\r\n  - 2\r\n"), "{a:1 b:[2]}");
    EXPECT_EQ(parse("  a: 1\n  b: 2\n"), "{a:1 b:2}");
}

TEST(yml, plain_scalars)
{
    EXPECT_EQ(parse("a: http://x.y/z#1"), "{a:http://x.y/z#1}");
    EXPECT_EQ(parse("a: 1 # comment\nb: 2#3\n"), "{a:1 b:2#3}");
    EXPECT_EQ(parse("a: 127.0.0.1:80  \nb: -1\nc: ?x\nd: :y"),
        "{a:127.0.0.1:80 b:-1 c:?x d::y}");
    EXPECT_EQ(parse("a b : it's [1]\n"), "{a b:it's [1]}");
    EXPECT_EQ(parse("错误: 已超出最大连接数%。"), "{错误:已超出最大连接数%。}");
    // more than one line.
    EXPECT_EQ(parse("a: 1\n  2\n\n\n  3\nb: 4"), "{a:1 2\n\n3 b:4}");
    EXPECT_EQ(parse("a: 1\n  # comment\nb: 2"), "{a:1 b:2}");
}

TEST(yml, quoted_scalars)
{
    EXPECT_EQ(parse("a: 'it''s \\n'\nb: \"x: # y\"\n"),
        "{a:it's \\n b:x: # y}");
    EXPECT_EQ(parse("\"a b\": 1\n'c:d' : 2\n"), "{a b:1 c:d:2}");
    EXPECT_EQ(parse("\"\\t\\\"\\\\\\/\\x41\\u4e2d\\U0001F600\\ud83d\\ude00\""),
        "\t\"\\/A中😀😀");
    EXPECT_EQ(parse("\"\\L\\N\\_\""), "\u2028\u0085\u00A0");
    // more than one line.
    EXPECT_EQ(parse("a: \"1  \n  2\n\n  3\\\n  4\\n\n  5\""),
        "{a:1 2\n34\n 5}");
    EXPECT_EQ(parse("a: '1\n\n  2'"), "{a:1\n2}");
    // null and numbers in quotes are texts.
    EXPECT_EQ(parse("['~', \"null\"]"), "[~ null]");
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse("'~'").ok());
    EXPECT_FALSE(doc.root().is_null());
    // '\0' in a text.
    ASSERT_TRUE(doc.parse("\"a\\0b\"").ok());
    EXPECT_EQ(str(doc.root().text()), std::string("a\0b", 3));
}

TEST(yml, block_scalars)
{
    EXPECT_EQ(parse("a: |\n  1\n    2\n\n  3\n\n\nb: x"),
        "{a:1\n  2\n\n3\n b:x}");
    EXPECT_EQ(parse("a: |-\n  1\n\nb: |+\n  2\n\nc: x"), "{a:1 b:2\n\n c:x}");
    EXPECT_EQ(parse("a: >\n  1\n  2\n\n  3\n    4\n  5\n"),
        "{a:1 2\n3\n  4\n5\n}");
    EXPECT_EQ(parse("a: |2 # comment\n   1\n  2\n"), "{a: 1\n2\n}");
    EXPECT_EQ(parse("- |\n 1 # text\n- >-\n 2\n 3"), "[1 # text\n 2 3]");
    EXPECT_EQ(parse("a: |\nb: 1"), "{a: b:1}");
    EXPECT_EQ(parse("a: |\n     \nb: 1"), "{a: b:1}");
    EXPECT_EQ(parse("a: |\n  x"), "{a:x}");
    EXPECT_EQ(parse("|\n \n...\n"), "");
    EXPECT_EQ(parse("a: |\n  1\r\n  2\r\n"), "{a:1\n2\n}");
}

TEST(yml, flow_collections)
{
    EXPECT_EQ(parse("[]"), "[]");
    EXPECT_EQ(parse("{ }"), "{}");
    EXPECT_EQ(parse("a: [1, 'x, y', [2], {b: 3},]"),
        "{a:[1 x, y [2] {b:3}]}");
    EXPECT_EQ(parse("{a: 1, b, c: , \"d\":2, e: http://x}"),
        "{a:1 b:~ c:~ d:2 e:http://x}");
    EXPECT_EQ(parse("a: [\n  1, # one\n  2\n]\nb: {\n  c: 3\n  }\n"),
        "{a:[1 2] b:{c:3}}");
    EXPECT_EQ(parse("[a: 1, b: 2]"), "[{a:1} {b:2}]");
    EXPECT_EQ(parse("[1\n 2,\t3]"), "[1 2 3]");
    // json.
    EXPECT_EQ(parse("{\n\t\"a\": [true, null, -1.5e3],\n\t\"b\": {\"c\":\"\"}\n"
        "}\n"), "{a:[true ~ -1.5e3] b:{c:}}");
}

TEST(yml, anchors)
{
    EXPECT_EQ(parse("a: &x 1\nb: *x\nc: [*x, *x]"), "{a:1 b:1 c:[1 1]}");
    EXPECT_EQ(parse("a: &x\n  k: 1\nb: *x\nc: &y [2]\nd: *y\n"),
        "{a:{k:1} b:{k:1} c:[2] d:[2]}");
    EXPECT_EQ(parse("- &x\n- *x\n- &x 2\n- *x"), "[~ ~ 2 2]");
    EXPECT_EQ(parse("&x\na: 1"), "{a:1}");
    // an alias has its own key and next node.
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse("a: &x 1\nb: *x\nc: 3").ok());
    EXPECT_EQ(str(doc.root().child("b").key()), "b");
    EXPECT_EQ(str(doc.root().child("b").next_sibling().key()), "c");
}

////////////////////////////////////////////////////////////////////////////////
TEST(yml, errors)
{
    const char* const map_here = "a map is not allowed here, check the "
        "indentation or quote the text";
    const char* const anchor_key = "anchor of a key is not supported, put the "
        "anchor of a map in the line above";
    const char* const start = "a text can't start with this character, quote "
        "it";
    const struct { const char* text; const char* pos; const char* message; }
    cases[] =
    {
        // indentation
        { "a: 1\n b: 2", "line 2, column 3", map_here },
        { "a: 'x'\n b: 2", "line 2, column 2", "bad indentation of a map" },
        { "a:\n  b: 1\n c: 2", "line 3, column 2", "bad indentation of a map" },
        { "a:\n  - 1\n - 2", "line 3, column 2", nullptr },
        { "a:\n\tb: 1", "line 2, column 1",
            "tab can't be used as indentation" },
        { "a: b: c", "line 1, column 4", map_here },
        { "a: - 1", "line 1, column 4", "a sequence is not allowed here" },
        { "- 1\nb: 2", "line 2, column 1", "'- ' is expected in a sequence" },
        { "a: 1\nb", "line 2, column 2", "': ' is expected behind the key" },
        { "a: 1\n- 2", "line 2, column 1", nullptr },
        { "a: [\nb]", "line 2, column 1",
            "bad indentation of a flow collection" },
        { "a: 'x\ny'", "line 2, column 1", "bad indentation of a quoted text" },
        { "a: |\n    \n  x", "line 3, column 3", "empty line has more spaces "
            "than the first line of the block text" },
        // not closed
        { "a: 'x", "line 1, column 4", "quoted text is not closed" },
        { "a: \"x\\\"", "line 1, column 4", "quoted text is not closed" },
        { "a: [1, 2", "line 1, column 9", "flow collection is not closed" },
        { "a: {b: 1]", "line 1, column 9", "',' or '}' is expected" },
        { "a: [1, , 2]", "line 1, column 8",
            "value is expected before ','" },
        // texts
        { "a: 'x' y", "line 1, column 8",
            "unexpected content behind the value" },
        { "a: \"\\q\"", "line 1, column 5",
            "unknown escape, '\\' must be written as '\\\\'" },
        { "a: \"\\ud800\"", "line 1, column 5",
            "escape is not a valid character" },
        { "a: \"\\xg0\"", "line 1, column 7",
            "invalid hex digit of an escape" },
        { "a: @x", "line 1, column 4", start },
        { "a: %x", "line 1, column 4", start },
        { "a: |x", "line 1, column 5", "invalid header of a block text" },
        { "中: \xFF", "line 1, column 4", "invalid utf-8" },
        // keys
        { "a: 1\nb: 2\na: 3", "line 3, column 1", "key is repeated" },
        { "{a: 1, 'a': 2}", "line 1, column 8", "key is repeated" },
        // anchors
        { "a: *x", "line 1, column 4", "anchor is not defined" },
        { "a: &x [*x]", "line 1, column 8",
            "alias is in the node of its anchor" },
        { "a: &x &y 1", "line 1, column 7", "a node can't have two anchors" },
        { "a: & 1", "line 1, column 5", "name of the anchor is empty" },
        // not supported
        { "&x a: 1", "line 1, column 4", anchor_key },
        { "a: 1\n&x b: 1", "line 2, column 1", anchor_key },
        { "a: !!str 1", "line 1, column 4", "tag is not supported" },
        { "%YAML 1.2\n---\na: 1", "line 1, column 1",
            "directive is not supported" },
        { "a: 1\n---\nb: 2", "line 2, column 1",
            "more than one document is not supported" },
        { "? a\n: 1", "line 1, column 1",
            "complex key '? ' is not supported" },
        { "a: &x {b: 1}\nc:\n  <<: *x", "line 3, column 3",
            "merge key '<<' is not supported" },
        { ": 1", "line 1, column 1", "empty key is not supported" },
        { "[1]: 2", "line 1, column 1",
            "collection as a key is not supported" },
        { "a: &x 1\n*x : 2", "line 2, column 1",
            "alias as a key is not supported" },
    };
    for (const auto& c : cases)
    {
        const std::string r = parse(c.text);
        if (c.message != nullptr)
        {
            EXPECT_EQ(r, std::string(c.pos) + ": " + c.message) << c.text;
        }
        else
        {
            EXPECT_EQ(r.substr(0, strlen(c.pos)), c.pos) << c.text;
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
TEST(yml, large_map)
{
    std::string text;
    for (int i = 0; i < 100000; ++i)
    {
        text += "key" + std::to_string(i) + ": " + std::to_string(i) + "\n";
    }
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse(text.data(), text.size()).ok());
    EXPECT_EQ(doc.root().size(), 100000u);
    EXPECT_EQ(doc.root().child("key99999").as<int>(), 99999);
    EXPECT_EQ(parse(text + "key500: 1"),
        "line 100001, column 1: key is repeated");
}

TEST(yml, depth_limit)
{
    const std::string ok(100, '['), bad(100000, '[');
    EXPECT_EQ(parse(ok + std::string(100, ']')).size(), 200u);
    EXPECT_NE(parse(bad).find("too many levels"), std::string::npos);
    std::string seq;
    for (int i = 0; i < 100000; ++i) { seq += "- "; }
    EXPECT_NE(parse(seq).find("too many levels"), std::string::npos);
}

TEST(yml, alias_bomb)
{
    // 10^30 nodes if the aliases were copied.
    std::string text = "a0: &a0 [x]\n";
    for (int i = 1; i <= 30; ++i)
    {
        const std::string ref = "*a" + std::to_string(i - 1);
        const std::string name = "a" + std::to_string(i);
        text += name + ": &" + name + " [";
        for (int j = 0; j < 10; ++j) { text += (j ? ", " : "") + ref; }
        text += "]\n";
    }
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse(text.data(), text.size()).ok());
    EXPECT_EQ(doc.root().child("a30").size(), 10u);
}

TEST(yml, read_config)
{
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse(
        "log:\n  async: yes\n  size: 0x10\n  rate: 0.5\n  none: ~\n"
        "country: no\nports: [1, 2, 3]\n").ok());
    const eco::yml::node root = doc.root();
    EXPECT_TRUE(root.child("log").child("async").as<bool>());
    EXPECT_EQ(root.child("log").child("size").as<uint32_t>(), 16u);
    EXPECT_EQ(root.child("log").child("rate").as<double>(), 0.5);
    EXPECT_EQ(str(root.child("country").text()), "no");
    EXPECT_EQ(root.child("ports").at(2).as<int>(), 3);
    // the null value and a missing node.
    EXPECT_TRUE(root.child("log").child("none").is_null());
    EXPECT_EQ(root.child("log").child("none").as<std::string>("x"), "x");
    const eco::yml::node none = root.child("none").child("none").at(3);
    EXPECT_TRUE(none.null());
    EXPECT_FALSE(none.is_null());
    EXPECT_EQ(none.as<int>(7), 7);
    EXPECT_EQ(none.size(), 0u);
    int sum = 0;
    for (eco::yml::node n : root.child("ports")) { sum += n.as<int>(); }
    EXPECT_EQ(sum, 6);
}

TEST(yml, document_reuse_and_move)
{
    eco::yml::document doc;
    ASSERT_TRUE(doc.parse("a: 1").ok());
    EXPECT_FALSE(doc.parse("a: [").ok());
    EXPECT_TRUE(doc.root().null());
    ASSERT_TRUE(doc.parse("a: 2").ok());
    eco::yml::document other(std::move(doc));
    EXPECT_TRUE(doc.root().null());
    EXPECT_EQ(other.root().child("a").as<int>(), 2);
    doc = std::move(other);
    EXPECT_EQ(doc.root().child("a").as<int>(), 2);
    EXPECT_EQ(doc.load_file("/none/none.yml").text(), "file can't be read");
}

#ifdef ECO_TEST_CONFIG_DIR
TEST(yml, eco_config_files)
{
    // json is a subset of yml.
    const std::string dir = ECO_TEST_CONFIG_DIR;
    eco::yml::document doc;
    ASSERT_EQ(doc.load_file((dir + "/eco_new.json").c_str()).text(), "");
    const eco::yml::node logger = doc.root().child("eco").child("logger");
    EXPECT_EQ(logger.child("sink").size(), 3u);
    EXPECT_TRUE(logger.child("async").child("enable").as<bool>());
}
#endif


////////////////////////////////////////////////////////////////////////////////
// any text is parsed or rejected, without reading out of the text.
TEST(yml, truncated_and_random_text)
{
    const std::vector<std::string> seeds =
    {
        "# log\na: &x\n  k: [1, 2, {z: 3}]\n  t: 'it''s'\nb: *x\nc:\n- 1\n"
        "- - 2\n  - 3\n- k: v\n  w: \"a\\tb\\u4e2d\"\n",
        "t: |\n  1\n    2\n\n  3\nf: >-\n  a\n  b\n\n  c\np: one\n  two\n\n"
        "  three\nq: \"x\n  y\\\n\n  z\"\r\ne: ~\n",
        "---\nh: [127.0.0.1:80,\n  http://b.c/d#e, \"x, y\"]\nm: {a: 1, 'b': 2,"
        "\n  c: [x]}\ne:\nl: 中文 text\n...\n",
    };
    const std::vector<std::string> tokens =
    {
        " ", "  ", "\n", "\n  ", "\n- ", "- ", ": ", ":", " #", "\"", "'", "[",
        "]", "{", "}", ",", "|", ">", "|2-\n", ">+\n", "&x ", "*x", "\\", "\\\n",
        "? ", "!", "\r", "\t", "\n---\n", "\n...\n", "~", "\xE4", "中",
    };
    markup_test::fuzz(seeds, tokens,
        [](const std::string& text) { return parse(text); });
}
