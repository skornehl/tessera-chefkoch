#include "kitchen.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace esphome::chefkoch {

using tessera::Font;
using tessera::Tone;
namespace ui = tessera::ui;

static constexpr const char *BROWSE = "call_service:chefkoch.browse";
static constexpr const char *LOAD = "call_service:chefkoch.load_recipe";
static constexpr const char *SAVE = "call_service:chefkoch.save_recipe";
static constexpr const char *LINES_OF = "call_service:chefkoch.ingredients";
static constexpr const char *SHOP_FOR = "call_service:chefkoch.add_ingredients_to_list";
static constexpr uint32_t HEART = 0xF02D1;         // mdi:heart
static constexpr const char *ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ#";
static constexpr uint32_t TYPING_MS = 700;        // a search waits until the typing rests this long
static constexpr uint32_t WORD_MS = 5000;         // how long a word such as "On the list" stays
static constexpr uint32_t SURE_MS = 4000;         // how long a key waits for its second tap
static constexpr uint32_t TIMER_REST_MS = 30000;  // how long the timer key rests after it started one
static constexpr uint32_t ANSWER_MS = 25000;      // a question without an answer by then failed
static constexpr uint32_t FRESH_MS = 600000;      // the Kochbuch's page is asked again after this
static constexpr uint32_t DONE_SECONDS = 600;     // how long the page says that the timer ended

static void show(lv_obj_t *obj, bool on) {
  if (on) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}
static int number(JsonVariantConst v) {
  if (v.is<int>()) return v.as<int>();
  if (v.is<float>()) return static_cast<int>(v.as<float>());
  const char *s = v | "";
  return static_cast<int>(std::strtol(s, nullptr, 10));
}
static bool truth(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>();
  const char *s = v | "";
  return std::strcmp(s, "True") == 0 || std::strcmp(s, "true") == 0;
}
// A text that came as a list of pieces, never cut inside a character.
static void join(JsonVariantConst pieces, char *out, size_t size) {
  size_t at = 0;
  for (JsonVariantConst piece : pieces.as<JsonArrayConst>()) {
    const char *s = piece | "";
    const size_t n = std::strlen(s);
    if (at + n >= size) break;
    std::memcpy(out + at, s, n);
    at += n;
  }
  out[at] = '\0';
}
static void copy(char *out, size_t size, const char *text) { snprintf(out, size, "%s", text); }
static bool due(uint32_t at) { return at && static_cast<int32_t>(esphome::millis() - at) >= 0; }
static uint32_t in(uint32_t ms) { return std::max<uint32_t>(1, esphome::millis() + ms); }

Kitchen::Kitchen(Chefkoch *plugin) : plugin_(plugin) { plugin_->add(this); }
Kitchen::~Kitchen() { plugin_->remove(this); }

const char *Kitchen::text(const char *key) const { return plugin_->text(key); }

void Kitchen::create(const tessera::TileContext &c) {
  width_ = c.width;
  height_ = c.height;
  back_ = c.options["back"] | "";
  next_ = c.options["next"] | "";
  finish_ = c.options["finish"] | "";
  timer_start_ = c.options["timer_start"] | "";
  timer_stop_ = c.options["timer_stop"] | "";
  list_ = c.options["list"] | "";

  // A letter of the alphabet and a key of the keyboard need a finger's width: 27 and 11 of them in a row.
  small_ = width_ < ui::mm(150) || height_ < ui::mm(80);
  gap_ = ui::px(10);
  empty_ = ui::text(c.parent, Font::HEADLINE, theme::MUTED);
  lv_obj_set_size(empty_, width_, 3 * ui::line_height(Font::HEADLINE));
  lv_obj_set_style_text_align(empty_, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(empty_, 0, std::max(0, height_ / 2 - ui::line_height(Font::HEADLINE)));
  if (small_) {
    ui::set_text(empty_, text("small"));
    return;
  }

  key_h_ = std::max(ui::mm(9), ui::line_height(Font::BODY_LARGE) + ui::px(12));
  title_ = ui::label(c.parent, Font::HEADLINE, theme::INK);
  middle_ = ui::label(c.parent, Font::BODY_LARGE, theme::MUTED);
  lv_obj_set_style_text_align(middle_, LV_TEXT_ALIGN_CENTER, 0);
  body_ = ui::text(c.parent, Font::HEADLINE, theme::INK);
  track_ = ui::block(c.parent, theme::TRACK);
  bar_ = ui::block(c.parent, theme::ACCENT);

  const bool pictures = ui::pictures();
  for (auto &card : cards_) {
    card.box = ui::block(c.parent, theme::TRACK);
    ui::takes_taps(card.box);
    if (pictures) card.picture = ui::picture(card.box);
    card.title = ui::text(card.box, Font::BODY, theme::INK);
    card.meta = ui::label(card.box, Font::BODY, theme::MUTED);
    // Made last, so it lies over the picture.
    card.heart = ui::block(card.box, theme::TRACK);
    ui::takes_taps(card.heart);
    card.heart_icon = ui::label(card.heart, Font::ICON_SMALL, theme::MUTED);
    lv_obj_set_style_text_align(card.heart_icon, LV_TEXT_ALIGN_CENTER, 0);
    ui::set_text(card.heart_icon, ui::icon(HEART));
  }
  for (auto &key : keys_) {
    key.box = ui::block(c.parent, theme::TRACK);
    ui::takes_taps(key.box);
    key.label = ui::label(key.box, Font::BODY_LARGE, theme::INK);
  }
}

// ---- What Home Assistant says ----

void Kitchen::on_state(JsonObjectConst data) {
  chosen_ = !data["state"].isNull();
  const char *state = data["state"] | "";
  JsonObjectConst a = data["attributes"];
  const bool was_cooking = cooking_;
  const int was_step = step_;
  char was_id[sizeof(recipe_id_)];
  std::memcpy(was_id, recipe_id_, sizeof(was_id));

  copy(recipe_id_, sizeof(recipe_id_), a["rezept_id"] | "");
  cooking_ = chosen_ && recipe_id_[0] && std::strcmp(state, "unavailable") != 0 && std::strcmp(state, "unknown") != 0;
  step_ = number(a["schritt"]);
  total_steps_ = number(a["schritte_gesamt"]);
  minutes_ = number(a["timer_minuten"]);
  last_ = truth(a["letzter_schritt"]);
  recipe_.clear();
  for (JsonVariantConst piece : a["rezept_stuecke"].as<JsonArrayConst>()) recipe_ += piece | "";
  words_.clear();
  for (JsonVariantConst piece : a["text_stuecke"].as<JsonArrayConst>()) words_ += piece | "";

  JsonObjectConst timer = data["entities"]["timer"];
  const uint32_t ends = std::strcmp(timer["state"] | "", "active") == 0 ? timer["attributes"]["finishes_at"] | 0u : 0u;
  // It ended by itself when it goes at its time; before that someone stopped it.
  if (timer_ends_ && !ends && epoch_ + 3 >= timer_ends_) timer_done_ = epoch_ + DONE_SECONDS;
  if (ends) timer_done_ = 0;
  timer_ends_ = ends;

  const bool other = std::strcmp(was_id, recipe_id_) != 0;
  if (other) {
    std::memset(picks_, 0, sizeof(picks_));
    lines_of_[0] = '\0';
  }
  // The page follows the stove: another recipe, or another step, also one taken elsewhere. A recipe that ended goes
  // back to the Kochbuch. Whoever is looking for a recipe is left alone while nothing of that changed.
  if (!known_ || other || cooking_ != was_cooking || step_ != was_step) {
    if (cooking_) show_view(step_ == 0 ? View::LIST : View::COOK);
    else if (!known_ || was_cooking) show_view(View::BOOK);
  }
  known_ = true;
  dirty_ = body_dirty_ = true;
}

bool Kitchen::answer(uint32_t re, bool ok, JsonObjectConst result) {
  if (re == asked_recipes_) {
    asked_recipes_ = 0;
    dirty_ = true;
    if (!ok || result.isNull()) {
      say(text("failed"));
      recipes_at_ = in(0);
      return true;
    }
    page_ = want_page_ = std::max(1, number(result["page"]));
    pages_ = std::max(1, number(result["pages"]));
    total_ = number(result["total"]);
    offline_ = result["offline"] | false;
    if (view_ == View::BOOK) {
      book_page_ = page_;
      copy(letters_, sizeof(letters_), result["letters"] | "");
    }
    recipes_used_ = 0;
    for (JsonObjectConst item : result["items"].as<JsonArrayConst>()) {
      if (recipes_used_ >= CARDS) break;
      Recipe &r = recipes_[recipes_used_++];
      copy(r.id, sizeof(r.id), item["id"] | "");
      copy(r.image, sizeof(r.image), item["image"] | "");
      join(item["title"], r.title, sizeof(r.title));
      r.letter = (item["letter"] | "")[0];
      r.minutes = number(item["minutes"]);
      r.rating = item["rating"] | 0.0f;
      r.own = item["own"] | false;
    }
    have_page_ = true;
    recipes_at_ = in(0);
    return true;
  }
  if (re == asked_load_) {
    asked_load_ = 0;
    dirty_ = true;
    if (!ok) say(text("failed"));
    else {
      word_.clear();
      // The sensor says the rest; the same recipe again changes nothing there, so the page goes on here.
      if (cooking_) show_view(step_ == 0 ? View::LIST : View::COOK);
    }
    return true;
  }
  if (re == asked_lines_) {
    asked_lines_ = 0;
    dirty_ = true;
    if (!ok || result.isNull()) {
      say(text("failed"));
      return true;
    }
    copy(lines_of_, sizeof(lines_of_), result["id"] | "");
    servings_ = number(result["servings"]);
    list_page_ = std::max(1, number(result["page"]));
    list_pages_ = std::max(1, number(result["pages"]));
    lines_used_ = 0;
    for (JsonObjectConst item : result["items"].as<JsonArrayConst>()) {
      if (lines_used_ >= LINES) break;
      Line &line = lines_[lines_used_++];
      line.index = number(item["i"]);
      line.group = item["header"] | false;
      join(item["text"], line.text, sizeof(line.text));
    }
    return true;
  }
  if (re == asked_save_) {
    asked_save_ = 0;
    dirty_ = true;
    say(text(ok ? "saved" : "failed"));
    if (ok)
      for (int i = 0; i < recipes_used_; ++i)
        if (std::strcmp(recipes_[i].id, saving_) == 0) recipes_[i].own = true;
    return true;
  }
  if (re == asked_shop_) {
    asked_shop_ = 0;
    dirty_ = true;
    if (ok) {
      std::memset(picks_, 0, sizeof(picks_));
      say(tessera::format(text("on_list"), number(result["added"])));
    } else {
      say(text("failed"));
    }
    return true;
  }
  return false;
}

// ---- What the page asks ----

uint32_t Kitchen::ask(const char *service, JsonDocument &request) {
  request["ask"] = service;
  if (request["data"].isNull()) request["data"].to<JsonObject>();
  const uint32_t re = tessera::send(plugin_, request.as<JsonObjectConst>());
  if (!re) say(text("failed"));
  asked_at_ = in(ANSWER_MS);
  dirty_ = true;
  return re;
}

void Kitchen::ask_recipes(int page, char letter) {
  JsonDocument request;
  JsonObject data = request["data"].to<JsonObject>();
  data["per_page"] = view_ == View::TYPE ? columns_ : columns_ * rows_;
  if (letter) {
    const char one[2] = {letter, '\0'};
    data["letter"] = std::string(one);
  } else {
    data["page"] = page;
  }
  if (view_ != View::BOOK) data["query"] = roomy::plain(query_);
  want_page_ = page;
  recipes_at_ = in(0);
  asked_recipes_ = ask(BROWSE, request);
}

void Kitchen::ask_lines(int page) {
  JsonDocument request;
  request["data"]["page"] = page;
  request["data"]["per_page"] = list_columns_ * list_rows_;
  asked_lines_ = ask(LINES_OF, request);
}

void Kitchen::open_recipe(const Recipe &recipe) {
  if (asked_load_) return;
  if (cooking_) {
    // The recipe on the stove goes on where it is; another one takes its place only with a second tap.
    if (std::strcmp(recipe.id, recipe_id_) == 0) return show_view(step_ == 0 ? View::LIST : View::COOK);
    if (step_ > 0 && (std::strcmp(recipe.id, replace_) != 0 || !word_until_)) {
      copy(replace_, sizeof(replace_), recipe.id);
      return say(text("replace"));
    }
  }
  replace_[0] = '\0';
  JsonDocument request;
  request["data"]["recipe_id"] = std::string(recipe.id);
  asked_load_ = ask(LOAD, request);
  if (asked_load_) say(text("loading"));
}

// Into the Kochbuch on Chefkoch; one at a time.
void Kitchen::save_recipe(const Recipe &recipe) {
  if (asked_save_ || recipe.own) return;
  JsonDocument request;
  request["data"]["recipe_id"] = std::string(recipe.id);
  copy(saving_, sizeof(saving_), recipe.id);
  asked_save_ = ask(SAVE, request);
  if (asked_save_) say(text("saving"));
}

void Kitchen::press(const tessera::Text &button) {
  if (!button.empty() && !tessera::action("button.press", roomy::plain(button))) say(text("failed"));
}
bool Kitchen::run(const tessera::Text &script) {
  if (script.empty()) return false;
  if (tessera::action("script.turn_on", roomy::plain(script))) return true;
  say(text("failed"));
  return false;
}

void Kitchen::say(const std::string &words) {
  word_ = roomy::text(words);
  word_until_ = in(WORD_MS);
  dirty_ = true;
}

// Whether this is the second tap on a key that ends something; the first asks for it.
bool Kitchen::sure(Act act) {
  if (sure_ == act && !due(sure_until_)) {
    sure_ = Act::NONE;
    return true;
  }
  sure_ = act;
  sure_until_ = in(SURE_MS);
  return false;
}

int Kitchen::picks() const {
  int n = 0;
  for (uint32_t bits : picks_)
    for (; bits; bits &= bits - 1) ++n;
  return n;
}

void Kitchen::show_view(View view) {
  if (small_) return;
  const bool recipes = view == View::BOOK || view == View::TYPE || view == View::FOUND;
  if (view != view_ || !known_) {
    if (recipes) {
      recipes_used_ = 0;
      have_page_ = false;
      asked_recipes_ = 0;
      search_at_ = 0;
      recipes_at_ = 0;
      page_ = want_page_ = pages_ = 1;
      total_ = 0;
      // Places that move take their pictures away first, or each shows a cut of the old ones until the new are here.
      for (auto &card : cards_) if (card.picture) ui::set_picture(card.picture, "");
    }
    sure_ = Act::NONE;
  }
  view_ = view;
  dirty_ = body_dirty_ = true;
}

// ---- The clock ----

void Kitchen::on_tick(uint32_t epoch) {
  if (small_) return;
  epoch_ = epoch;
  if (due(word_until_)) {
    word_until_ = 0;
    word_.clear();
    dirty_ = true;
  }
  if (sure_ != Act::NONE && due(sure_until_)) {
    sure_ = Act::NONE;
    dirty_ = true;
  }
  if (due(timer_rests_)) timer_rests_ = 0, dirty_ = true;
  if (timer_done_ && epoch >= timer_done_) timer_done_ = 0, dirty_ = true;
  if (timer_ends_ && !dirty_) {   // its minutes and seconds, in its key alone while they stay as wide
    const std::string left = clock_text();
    if (timer_key_ >= 0 && left.size() == timer_chars_ && sure_ != Act::TIMER_STOP) ui::set_text(keys_[timer_key_].label, left);
    else dirty_ = true;
  }
  if (due(asked_at_) && (asked_recipes_ || asked_lines_ || asked_load_ || asked_shop_ || asked_save_)) {
    asked_recipes_ = asked_lines_ = asked_load_ = asked_shop_ = asked_save_ = 0;
    asked_at_ = 0;
    recipes_at_ = in(0);
    say(text("failed"));
  }

  // What the view shows and does not have yet; after a failure a while later again.
  const uint32_t since = recipes_at_ ? esphome::millis() - recipes_at_ : UINT32_MAX;
  if (view_ == View::BOOK && !asked_recipes_ && since >= (have_page_ ? FRESH_MS : 15000)) ask_recipes(have_page_ ? page_ : book_page_);
  if (view_ == View::FOUND && !have_page_ && !asked_recipes_ && since >= 15000) ask_recipes(1);
  if (view_ == View::TYPE && due(search_at_)) {
    search_at_ = 0;
    ask_recipes(1);
  }
  if (view_ == View::LIST && cooking_ && !asked_lines_ && std::strcmp(lines_of_, recipe_id_) != 0 && word_.empty())
    ask_lines(1);

  if (dirty_) layout();
}

void Kitchen::on_theme() { dirty_ = body_dirty_ = true; }

// ---- The finger ----

bool Kitchen::tap_repeats() {
  const tessera::Point p = tessera::tap_point();
  for (int i = 0; i < used_; ++i) {
    const Key &k = keys_[i];
    if (p.x < k.x || p.x >= k.x + k.w || p.y < k.y || p.y >= k.y + k.h) continue;
    return k.act == Act::TYPED || k.act == Act::ERASE || k.act == Act::PAGE;
  }
  return false;
}

void Kitchen::on_tap() {
  if (small_) return;
  const tessera::Point p = tessera::tap_point();
  if (p.x < 0) return;
  for (int i = 0; i < used_; ++i) {
    const Key &k = keys_[i];
    if (p.x < k.x || p.x >= k.x + k.w || p.y < k.y || p.y >= k.y + k.h) continue;
    act(k);
    layout();
    return;
  }
  for (int i = 0; i < cards_used_; ++i) {
    const Card &c = cards_[i];
    if (p.x < c.x || p.x >= c.x + c.w || p.y < c.y || p.y >= c.y + c.h) continue;
    if (p.x >= c.heart_x && p.x < c.heart_x + c.heart_w && p.y < c.y + c.heart_w) save_recipe(recipes_[i]);
    else open_recipe(recipes_[i]);
    layout();
    return;
  }
  // The words themselves: on in the right half, back in the left.
  if (view_ == View::COOK && p.y > key_h_ + gap_ && p.y < height_ - key_h_ - gap_) press(p.x >= width_ / 2 && !last_ ? next_ : p.x < width_ / 2 ? back_ : tessera::Text());
}

void Kitchen::act(const Key &key) {
  const int arg = key.arg;
  dirty_ = true;
  if (key.act != sure_) sure_ = Act::NONE;
  switch (key.act) {
    case Act::NONE: break;
    case Act::LETTER: ask_recipes(want_page_, static_cast<char>(arg)); break;
    case Act::PAGE: ask_recipes(std::min(pages_, std::max(1, want_page_ + arg))); break;
    case Act::BOOK: show_view(View::BOOK); break;
    case Act::SEARCH:
      if (view_ == View::BOOK) query_.clear();
      show_view(View::TYPE);
      if (!query_.empty()) search_at_ = in(0);
      break;
    case Act::TYPED:
    case Act::SPACE: {
      const std::string typed = key.act == Act::SPACE ? " " : lv_label_get_text(key.label);
      if (query_.size() + typed.size() > QUERY_BYTES || (typed == " " && (query_.empty() || query_.back() == ' '))) break;
      query_ += typed.c_str();
      search_at_ = in(TYPING_MS);
      break;
    }
    case Act::ERASE:
      while (!query_.empty() && (static_cast<unsigned char>(query_.back()) & 0xC0) == 0x80) query_.pop_back();
      if (!query_.empty()) query_.pop_back();
      search_at_ = in(TYPING_MS);
      break;
    case Act::CLEAR: query_.clear(); break;
    case Act::FIND:
      if (query_.empty()) break;
      show_view(View::FOUND);
      ask_recipes(1);
      break;
    case Act::PICK:
      sure_ = Act::NONE;
      if (arg >= 0 && arg < MOST_PICKS) picks_[arg / 32] ^= 1u << (arg % 32);
      break;
    case Act::LIST_PAGE: ask_lines(std::min(list_pages_, std::max(1, list_page_ + arg))); break;
    case Act::SHOP: {
      if (asked_shop_ || (!picks() && !sure(Act::SHOP))) break;
      JsonDocument request;
      request["data"]["entity_id"] = roomy::plain(list_);
      if (picks()) {
        JsonArray items = request["data"]["items"].to<JsonArray>();
        for (int i = 0; i < MOST_PICKS; ++i) if (picked(i)) items.add(i);
      }
      asked_shop_ = ask(SHOP_FOR, request);
      break;
    }
    case Act::COOK:
      if (step_ == 0) press(next_);
      else show_view(View::COOK);
      break;
    case Act::LIST: show_view(View::LIST); break;
    case Act::STEP_BACK: press(back_); break;
    case Act::STEP_NEXT: press(last_ ? finish_ : next_); break;
    case Act::TIMER_START:
      if (run(timer_start_)) timer_rests_ = in(TIMER_REST_MS);
      break;
    case Act::TIMER_STOP:
      if (sure(Act::TIMER_STOP)) run(timer_stop_);
      break;
    case Act::TIMER_SEEN: timer_done_ = 0; break;
    case Act::END:
      if (sure(Act::END)) press(finish_);
      break;
  }
  // An empty field finds nothing.
  if (view_ == View::TYPE && query_.empty()) {
    search_at_ = asked_recipes_ = 0;
    recipes_used_ = 0;
    have_page_ = false;
  }
}

// ---- The page ----

Kitchen::Key &Kitchen::put(Act act, int arg, const std::string &words, int x, int y, int w, int h, Look look) {
  Key &k = keys_[std::min(used_, KEYS - 1)];
  if (used_ < KEYS) ++used_;
  k.x = x, k.y = y, k.w = w, k.h = h, k.act = act, k.arg = arg;
  const bool row = look == Look::ROW || look == Look::PICKED || look == Look::GROUP || look == Look::FIELD;
  const bool main = look == Look::MAIN || look == Look::PICKED;
  lv_obj_set_pos(k.box, x, y);
  lv_obj_set_size(k.box, w, h);
  ui::set_fill(k.box, Tone::NORMAL, main ? theme::ACCENT : theme::TRACK);
  lv_obj_set_style_bg_opa(k.box, look == Look::GROUP || look == Look::FADED ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  const int pad = row ? ui::px(12) : ui::px(3);
  const Font face = ui::text_width(words, Font::BODY_LARGE) <= w - 2 * pad ? Font::BODY_LARGE : Font::BODY;
  ui::set_font(k.label, face);
  ui::set_color(k.label, main ? theme::ON_ACCENT : look == Look::FADED ? theme::SUBTLE : look == Look::GROUP ? theme::MUTED : theme::INK);
  lv_obj_set_width(k.label, std::max(1, w - 2 * pad));
  lv_obj_set_pos(k.label, pad, (h - ui::line_height(face)) / 2);
  lv_obj_set_style_text_align(k.label, row ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
  ui::set_text(k.label, words);
  show(k.box, true);
  return k;
}

void Kitchen::layout() {
  dirty_ = false;
  used_ = cards_used_ = 0;
  right_ = width_;
  timer_key_ = -1;
  show(empty_, false);
  show(middle_, view_ != View::TYPE);
  for (auto *part : {body_, track_, bar_}) show(part, view_ == View::COOK);
  ui::set_color(middle_, theme::MUTED);
  ui::set_color(empty_, theme::MUTED);
  ui::set_fill(track_, Tone::NORMAL, theme::TRACK);
  ui::set_fill(bar_, Tone::NORMAL, theme::ACCENT);
  switch (view_) {
    case View::BOOK:
    case View::FOUND: layout_book(); break;
    case View::TYPE: layout_type(); break;
    case View::LIST: layout_list(); break;
    case View::COOK: layout_cook(); break;
  }
  for (int i = used_; i < KEYS; ++i) show(keys_[i].box, false);
  for (int i = cards_used_; i < CARDS; ++i) show(cards_[i].box, false);
}

// The row on top: keys from the right, then the title in the room left of them.
void Kitchen::head_key(Act act, const std::string &words, Look look) {
  const std::string shown = sure_ == act && sure_ != Act::NONE ? text("sure") : words;
  const int w = std::max(ui::mm(14), ui::text_width(shown, Font::BODY_LARGE) + ui::px(32));
  right_ -= w;
  put(act, 0, shown, right_, 0, w, key_h_, sure_ == act && sure_ != Act::NONE ? Look::MAIN : look);
  right_ -= gap_;
}

// What is left of the timer in words, "" when none runs.
std::string Kitchen::clock_text() const {
  if (!epoch_ || timer_ends_ <= epoch_) return "";
  const unsigned left = timer_ends_ - epoch_;
  char clock[16];
  if (left >= 3600) snprintf(clock, sizeof(clock), "%u:%02u:%02u", left / 3600, left / 60 % 60, left % 60);
  else snprintf(clock, sizeof(clock), "%u:%02u", left / 60, left % 60);
  return tessera::fill(text("timer_left"), "time", clock);
}

void Kitchen::head_timer() {
  const std::string left = clock_text();
  if (!left.empty()) {
    head_key(timer_stop_.empty() ? Act::NONE : Act::TIMER_STOP, left, Look::PLAIN);
    timer_key_ = used_ - 1;
    timer_chars_ = left.size();
  } else if (timer_done_) {
    head_key(Act::TIMER_SEEN, text("timer_done"), Look::MAIN);
  }
}

void Kitchen::head(const std::string &title) {
  lv_obj_set_width(title_, std::max(1, right_));
  lv_obj_set_pos(title_, 0, (key_h_ - ui::line_height(Font::HEADLINE)) / 2);
  ui::set_color(title_, theme::INK);
  ui::set_text(title_, title);
}

// The row at the bottom: back and on, and between them where we are, or a word for a moment.
void Kitchen::foot(Act back, bool can_back, Act next, bool can_next, const std::string &middle) {
  const int w = std::max(ui::mm(28), width_ / 6), y = height_ - key_h_;
  put(can_back ? back : Act::NONE, -1, text("back"), 0, y, w, key_h_, can_back ? Look::PLAIN : Look::FADED);
  put(can_next ? next : Act::NONE, 1, text("next"), width_ - w, y, w, key_h_, can_next ? Look::PLAIN : Look::FADED);
  lv_obj_set_width(middle_, std::max(1, width_ - 2 * (w + gap_)));
  lv_obj_set_pos(middle_, w + gap_, y + (key_h_ - ui::line_height(Font::BODY_LARGE)) / 2);
  ui::set_text(middle_, word_.empty() ? middle : roomy::plain(word_));
}

void Kitchen::cards(int columns, int rows, int y, int h) {
  const int w = (width_ - (columns - 1) * gap_) / columns;
  const int card_h = (h - (rows - 1) * gap_) / rows;
  const int pad = ui::px(8);
  const int line = ui::line_height(Font::BODY);
  const int picture_h = card_h - 3 * line - 2 * pad;
  for (int i = 0; i < recipes_used_ && i < columns * rows; ++i) {
    const Recipe &r = recipes_[i];
    Card &c = cards_[cards_used_++];
    c.x = i % columns * (w + gap_), c.y = y + i / columns * (card_h + gap_), c.w = w, c.h = card_h;
    lv_obj_set_pos(c.box, c.x, c.y);
    lv_obj_set_size(c.box, w, card_h);
    ui::set_fill(c.box, Tone::NORMAL, theme::TRACK);
    int text_y = pad;
    if (c.picture) {
      const bool room = picture_h >= ui::mm(8);
      show(c.picture, room);
      if (room) {
        lv_obj_set_pos(c.picture, 0, 0);
        lv_obj_set_size(c.picture, w, picture_h);
        ui::set_picture(c.picture, r.image[0] ? std::string("https://img.chefkoch-cdn.de/rezepte/") + r.id + "/bilder/" + r.image + "/crop-360x240/x.jpg" : "", tessera::Fit::COVER);
        text_y = picture_h + pad / 2;
      }
    }
    lv_obj_set_pos(c.title, pad, text_y);
    lv_obj_set_size(c.title, w - 2 * pad, 2 * line);
    ui::set_color(c.title, theme::INK);
    ui::set_text(c.title, r.title);
    std::string meta = r.minutes > 0 ? tessera::format(text("minutes"), r.minutes) : "";
    if (r.rating > 0) {
      char stars[12];
      snprintf(stars, sizeof(stars), "%.1f", static_cast<double>(r.rating));
      for (char *s = stars; *s; ++s) if (*s == '.') *s = *text("decimal");
      if (!meta.empty()) meta += " · ";
      meta += tessera::fill(text("rating"), "rating", stars);
    }
    if (r.own && view_ != View::BOOK) meta = std::string(text("own")) + (meta.empty() ? "" : " · ") + meta;
    lv_obj_set_pos(c.meta, pad, card_h - line - pad);
    lv_obj_set_width(c.meta, w - 2 * pad);
    ui::set_color(c.meta, theme::MUTED);
    ui::set_text(c.meta, meta);
    // Its heart, in the corner: blue when it is in the Kochbuch, else a key that puts it there.
    const bool search = view_ != View::BOOK, waits = asked_save_ && std::strcmp(r.id, saving_) == 0;
    const int heart_w = std::min(ui::mm(10), w / 3), icon_h = ui::line_height(Font::ICON_SMALL);
    c.heart_w = search ? heart_w : 0;
    c.heart_x = c.x + w - heart_w;
    show(c.heart, search);
    lv_obj_set_pos(c.heart, w - heart_w, 0);
    lv_obj_set_size(c.heart, heart_w, heart_w);
    ui::set_fill(c.heart, Tone::NORMAL, r.own ? theme::ACCENT : theme::TRACK);
    ui::set_color(c.heart_icon, r.own ? theme::ON_ACCENT : waits ? theme::SUBTLE : theme::INK);
    lv_obj_set_width(c.heart_icon, heart_w);
    lv_obj_set_pos(c.heart_icon, 0, (heart_w - icon_h) / 2);
    show(c.box, true);
  }
}

// The Kochbuch, or all that a search found: eight recipes, the letters (Kochbuch only) and the row of pages.
void Kitchen::layout_book() {
  const bool book = view_ == View::BOOK;
  if (cooking_) head_key(step_ ? Act::COOK : Act::LIST, text("go_on"), Look::MAIN);
  head_timer();
  head_key(Act::SEARCH, text("search"), Look::PLAIN);
  if (!book) head_key(Act::BOOK, text("book"), Look::PLAIN);
  head(book ? text("book") : tessera::fill(text("found"), "query", roomy::plain(query_)));

  int bottom = height_ - key_h_ - gap_;
  if (book) {
    const int letters = std::strlen(ALPHABET), gap = ui::px(4), h = ui::mm(9);
    const int w = (width_ - (letters - 1) * gap) / letters;
    bottom -= h;
    for (int i = 0; i < letters; ++i) {
      const char c = ALPHABET[i];
      const bool there = std::strchr(letters_, c) != nullptr;
      bool here = false;
      for (int r = 0; r < recipes_used_; ++r) here = here || recipes_[r].letter == c;
      put(there ? Act::LETTER : Act::NONE, c, std::string(1, c), i * (w + gap), bottom, w, h,
          here ? Look::MAIN : there ? Look::PLAIN : Look::FADED);
    }
    bottom -= gap_;
  }
  const int top = key_h_ + gap_;
  cards(columns_, rows_, top, bottom - top);
  if (!recipes_used_) {
    ui::set_text(empty_, text(!have_page_ ? "loading" : book ? "book_empty" : "found_none"));
    show(empty_, true);
  }
  std::string where = tessera::fill(tessera::format(text("page"), want_page_).c_str(), "total", std::to_string(pages_));
  if (have_page_) where += " · " + tessera::format(text("recipes"), total_);
  if (offline_ && !book) where = text("offline");
  foot(Act::PAGE, want_page_ > 1, Act::PAGE, want_page_ < pages_, where);
}

// The keyboard, the field above it, and the first recipes found between them.
void Kitchen::layout_type() {
  head_key(Act::BOOK, text("close"), Look::PLAIN);
  head_timer();
  head(word_.empty() ? text("search") : roomy::plain(word_));

  const int top = key_h_ + gap_;
  put(Act::NONE, 0, query_.empty() ? text("type") : roomy::plain(query_) + "|", 0, top, width_, key_h_, Look::FIELD);
  if (query_.empty()) ui::set_color(keys_[used_ - 1].label, theme::MUTED);

  const char *rows[4] = {"1234567890", text("keys_1"), text("keys_2"), text("keys_3")};
  const int gap = ui::px(6), h = ui::mm(9);
  const int w = (width_ - 10 * gap) / 11;
  int y = height_ - 5 * h - 4 * gap;
  const int keyboard = y;
  for (const char *row : rows) {
    int n = 0;
    for (const char *s = row; *s; ++s) if ((static_cast<unsigned char>(*s) & 0xC0) != 0x80) ++n;
    const bool erase = row == rows[3];
    int x = (width_ - n * (w + gap) - (erase ? 2 * w + gap : -gap)) / 2;
    for (const char *s = row; *s;) {
      const char *end = s + 1;
      while ((static_cast<unsigned char>(*end) & 0xC0) == 0x80) ++end;
      put(Act::TYPED, 0, std::string(s, end), x, y, w, h, Look::PLAIN);
      x += w + gap;
      s = end;
    }
    if (erase) put(Act::ERASE, 0, text("erase"), x, y, 2 * w + gap, h, Look::PLAIN);
    y += h + gap;
  }
  const int side = 2 * w + gap;
  put(Act::CLEAR, 0, text("clear"), 0, y, side, h, Look::PLAIN);
  put(Act::SPACE, 0, text("space"), side + gap, y, width_ - 2 * (side + gap), h, Look::PLAIN);
  put(query_.empty() ? Act::NONE : Act::FIND, 0, text("show_all"), width_ - side, y, side, h, query_.empty() ? Look::FADED : Look::MAIN);

  const int cards_y = top + key_h_ + gap_;
  cards(columns_, 1, cards_y, keyboard - gap_ - cards_y);
  if (!recipes_used_ && !query_.empty()) {
    ui::set_text(empty_, text(have_page_ && !asked_recipes_ && !search_at_ ? "found_none" : "searching"));
    lv_obj_set_pos(empty_, 0, cards_y + ui::line_height(Font::HEADLINE) / 2);
    show(empty_, true);
  }
}

void Kitchen::layout_list() {
  const bool mine = std::strcmp(lines_of_, recipe_id_) == 0;
  head_key(Act::END, text("end"), Look::PLAIN);
  head_timer();
  head_key(Act::BOOK, text("book"), Look::PLAIN);
  head(roomy::plain(recipe_));

  const int top = key_h_ + gap_, bottom = height_ - key_h_ - gap_;
  const int gap = ui::px(6), h = ui::mm(8);
  list_rows_ = std::max(1, std::min(LINES / list_columns_, (bottom - top + gap) / (h + gap)));
  const int w = (width_ - (list_columns_ - 1) * gap_) / list_columns_;
  if (mine)
    for (int i = 0; i < lines_used_ && i < list_columns_ * list_rows_; ++i) {
      const Line &line = lines_[i];
      put(line.group ? Act::NONE : Act::PICK, line.index, line.text, i / list_rows_ * (w + gap_), top + i % list_rows_ * (h + gap), w, h,
          line.group ? Look::GROUP : picked(line.index) ? Look::PICKED : Look::ROW);
    }
  if (!mine || !lines_used_) {
    ui::set_text(empty_, text(mine ? "lines_none" : "loading"));
    show(empty_, true);
  }

  // The bottom: the shopping list, the pages when there is more than one, and on to the steps.
  const int y = height_ - key_h_;
  const std::string shop = sure_ == Act::SHOP ? std::string(text("sure_all")) : picks() ? tessera::format(text("shop_some"), picks()) : std::string(text("shop_all"));
  const std::string on = step_ ? tessera::format(text("to_step"), step_) : std::string(text("start"));
  int left = 0, right = width_;
  if (!list_.empty()) {
    const int shop_w = ui::text_width(shop, Font::BODY_LARGE) + ui::px(36);
    put(Act::SHOP, 0, shop, 0, y, shop_w, key_h_, Look::PLAIN);
    left = shop_w + gap_;
  }
  const int on_w = std::max(ui::mm(28), ui::text_width(on, Font::BODY_LARGE) + ui::px(36));
  put(Act::COOK, 0, on, right - on_w, y, on_w, key_h_, Look::MAIN);
  right -= on_w + gap_;
  if (list_pages_ > 1 && mine) {
    const int page_w = ui::mm(12);
    put(list_page_ < list_pages_ ? Act::LIST_PAGE : Act::NONE, 1, ">", right - page_w, y, page_w, key_h_, list_page_ < list_pages_ ? Look::PLAIN : Look::FADED);
    put(list_page_ > 1 ? Act::LIST_PAGE : Act::NONE, -1, "<", right - 2 * page_w - gap_, y, page_w, key_h_, list_page_ > 1 ? Look::PLAIN : Look::FADED);
    right -= 2 * (page_w + gap_);
  }
  lv_obj_set_width(middle_, std::max(1, right - left));
  lv_obj_set_pos(middle_, left, y + (key_h_ - ui::line_height(Font::BODY_LARGE)) / 2);
  ui::set_text(middle_, !word_.empty() ? roomy::plain(word_) : servings_ > 0 && mine ? tessera::format(text("servings"), servings_) : std::string());
}

void Kitchen::layout_cook() {
  head_key(Act::END, text("end"), Look::PLAIN);
  head_timer();
  head_key(Act::LIST, text("ingredients"), Look::PLAIN);
  head(roomy::plain(recipe_));

  // How far we are, as a bar under the title.
  const int bar_h = std::max(4, ui::px(5));
  lv_obj_set_pos(track_, 0, key_h_ + gap_);
  lv_obj_set_size(track_, width_, bar_h);
  lv_obj_set_pos(bar_, 0, key_h_ + gap_);
  lv_obj_set_size(bar_, std::max(bar_h, width_ * std::min(step_, std::max(1, total_steps_)) / std::max(1, total_steps_)), bar_h);

  const int top = key_h_ + 2 * gap_ + bar_h, y = height_ - key_h_;
  fit_body(top, y - gap_ - top);

  const int w = std::max(ui::mm(28), width_ / 6);
  put(Act::STEP_BACK, 0, text("back"), 0, y, w, key_h_, Look::PLAIN);
  put(Act::STEP_NEXT, 0, text(last_ ? "finish" : "next"), width_ - w, y, w, key_h_, Look::MAIN);
  int left = w + gap_;
  if (minutes_ > 0 && !timer_start_.empty()) {
    const std::string start = tessera::format(text("timer"), minutes_);
    const int timer_w = std::max(w, ui::text_width(start, Font::BODY_LARGE) + ui::px(36));
    put(timer_rests_ ? Act::NONE : Act::TIMER_START, 0, start, left, y, timer_w, key_h_, timer_rests_ ? Look::FADED : Look::PLAIN);
    left += timer_w + gap_;
  }
  lv_obj_set_width(middle_, std::max(1, width_ - w - gap_ - left));
  lv_obj_set_pos(middle_, left, y + (key_h_ - ui::line_height(Font::BODY_LARGE)) / 2);
  ui::set_text(middle_, word_.empty() ? tessera::fill(tessera::format(text("step"), step_).c_str(), "total", std::to_string(total_steps_)) : roomy::plain(word_));
}

// The step's words in the largest font that has them all and fits.
void Kitchen::fit_body(int y, int h) {
  ui::set_color(body_, theme::INK);
  lv_obj_set_pos(body_, 0, y);
  lv_obj_set_size(body_, width_, h);
  if (!body_dirty_) return;
  body_dirty_ = false;
  const std::string words = roomy::plain(words_);
  const int32_t space = lv_obj_get_style_text_line_space(body_, LV_PART_MAIN);
  Font face = Font::BODY;
  for (Font f : {Font::VALUE, Font::HEADLINE, Font::BODY_LARGE}) {
    if (!ui::covers(words, f)) continue;
    lv_point_t size{};
    lv_text_get_size(&size, words.c_str(), ui::font(f), 0, space, width_, LV_TEXT_FLAG_NONE);
    if (size.y <= h) {
      face = f;
      break;
    }
  }
  ui::set_font(body_, face);
  ui::set_text(body_, words);
}

}  // namespace esphome::chefkoch
