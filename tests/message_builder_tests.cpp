#include <doctest/doctest.h>
#include "core/message_builder.h"
#include "core/loc.h"

using ck3::core::MessageBuilder;

TEST_CASE("fragments are space-joined") {
  MessageBuilder m;
  m.fragment("a").fragment("b").fragment("");
  CHECK(m.build() == "a b");
}

TEST_CASE("list items are comma-joined, fragments inside an item space-joined") {
  MessageBuilder m;
  m.list_item().fragment("Create").list_item().fragment("button").fragment("x").list_item().fragment("1 of 7");
  CHECK(m.build() == "Create, button x, 1 of 7");
}

TEST_CASE("no leading comma before the first item, empty fragments ignored") {
  MessageBuilder m;
  m.list_item().fragment("").list_item().fragment("only");
  CHECK(m.build() == "only");
}

TEST_CASE("single use") {
  MessageBuilder m;
  m.fragment("x");
  (void)m.build();
  CHECK_THROWS(m.fragment("y"));
  CHECK_THROWS(m.build());
}

TEST_CASE("a lone space fragment is rejected") {
  MessageBuilder m;
  CHECK_THROWS(m.fragment(" "));
}

TEST_CASE("the joins come from the language") {
  ck3::loc::Localizer& l = ck3::loc::current();
  l.set_language("japanese");
  l.add_table("japanese", "punctuation", {{"list", "\xE3\x80\x81"}, {"words", ""}, {"sentence", "\xE3\x80\x82"}});
  MessageBuilder m;
  m.list_item().fragment("A").fragment("B").list_item().fragment("C");
  std::string built = m.build();
  l.set_language("english");
  CHECK(built == "AB\xE3\x80\x81" "C");
  MessageBuilder e;
  e.list_item().fragment("A").fragment("B").list_item().fragment("C");
  CHECK(e.build() == "A B, C");
}
