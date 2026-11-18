#include "message_builder.h"
#include <stdexcept>
#include "core/loc.h"

namespace ck3::core {

void MessageBuilder::check_not_built() const {
  if (state_ == State::Built) throw std::logic_error("MessageBuilder used after build()");
}

MessageBuilder& MessageBuilder::fragment(std::string_view text) {
  check_not_built();
  if (text == " ") throw std::invalid_argument("fragment(\" \") is unnecessary: spaces are added between fragments automatically");
  if (text.empty()) return *this;
  const loc::Punctuation& p = loc::current().punctuation();
  const bool list_boundary = state_ == State::ListItem && !first_list_item_;
  if (state_ == State::ListItem) first_list_item_ = false;
  state_ = (state_ == State::ListItem || state_ == State::FragmentInList) ? State::FragmentInList : State::Fragment;
  if (!text_.empty()) text_ += list_boundary ? p.list : p.words;
  text_.append(text);
  return *this;
}

MessageBuilder& MessageBuilder::list_item() {
  check_not_built();
  state_ = State::ListItem;
  return *this;
}

std::string MessageBuilder::build() {
  check_not_built();
  state_ = State::Built;
  return std::move(text_);
}

}  // namespace ck3::core
