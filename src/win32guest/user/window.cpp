#include "win32guest/user/window.hpp"

#include <algorithm>
#include <cstring>

namespace win32guest::user {
namespace {

constexpr std::int32_t kCaption = 23;
constexpr std::int32_t kSizingFrame = 8; // SM_CXSIZEFRAME plus SM_CXPADDEDBORDER
constexpr std::int32_t kFixedFrame = 3;
constexpr std::int32_t kBorder = 1;
constexpr std::int32_t kClientEdge = 2;

} // namespace

Rect frame_insets(std::uint32_t style, std::uint32_t ex_style) {
  std::int32_t edge = 0;
  if ((style & kWsThickFrame) != 0) {
    edge = kSizingFrame;
  } else if ((style & kWsDlgFrame) != 0 || (ex_style & kWsExDlgModalFrame) != 0) {
    edge = kFixedFrame;
  } else if ((style & kWsBorder) != 0) {
    edge = kBorder;
  }
  if ((ex_style & kWsExClientEdge) != 0) {
    edge += kClientEdge;
  }
  const std::int32_t caption = (style & kWsCaption) == kWsCaption ? kCaption : 0;
  return {edge, edge + caption, edge, edge};
}

Rect window_rect_of(Rect client, std::uint32_t style, std::uint32_t ex_style) {
  const Rect insets = frame_insets(style, ex_style);
  return {
      client.left - insets.left, client.top - insets.top, client.right + insets.right, client.bottom + insets.bottom};
}

Window::Window(WindowCreation creation)
    : window_class_(std::move(creation.window_class)), procedure_(window_class_->procedure), style_(creation.style),
      ex_style_(creation.ex_style), text_(std::move(creation.text)), rect_(creation.rect), parent_(creation.parent),
      id_(creation.menu), instance_(creation.instance), thread_(creation.thread),
      extra_(window_class_->window_extra, 0) {}

Rect Window::client_rect() const {
  const Rect insets = frame_insets(style_, ex_style_);
  Rect client{
      rect_.left + insets.left, rect_.top + insets.top, rect_.right - insets.right, rect_.bottom - insets.bottom};
  client.right = std::max(client.right, client.left);
  client.bottom = std::max(client.bottom, client.top);
  return client;
}

std::optional<std::uint32_t> Window::long_at(std::int32_t index) const {
  switch (index) {
  case kGwlWndProc:
    return procedure_;
  case kGwlHInstance:
    return instance_;
  case kGwlHwndParent:
    return parent_;
  case kGwlId:
    return id_;
  case kGwlStyle:
    return style_;
  case kGwlExStyle:
    return ex_style_;
  case kGwlUserData:
    return user_data_;
  default:
    break;
  }
  if (index < 0 || static_cast<std::size_t>(index) + 4 > extra_.size()) {
    return std::nullopt;
  }
  std::uint32_t value = 0;
  std::memcpy(&value, extra_.data() + index, sizeof value);
  return value;
}

std::optional<std::uint32_t> Window::set_long(std::int32_t index, std::uint32_t value) {
  const std::optional<std::uint32_t> previous = long_at(index);
  if (!previous) {
    return std::nullopt;
  }
  switch (index) {
  case kGwlWndProc:
    procedure_ = value;
    break;
  case kGwlHInstance:
    instance_ = value;
    break;
  case kGwlHwndParent:
    parent_ = value;
    break;
  case kGwlId:
    id_ = value;
    break;
  case kGwlStyle:
    style_ = value;
    break;
  case kGwlExStyle:
    ex_style_ = value;
    break;
  case kGwlUserData:
    user_data_ = value;
    break;
  default:
    std::memcpy(extra_.data() + index, &value, sizeof value);
    break;
  }
  return previous;
}

} // namespace win32guest::user
