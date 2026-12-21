#pragma once
#include "chefkoch.h"
#include <cstdint>
#include <string>

namespace esphome::chefkoch {

// The kitchen page: one tile over the whole page that goes between five views. BOOK is the Kochbuch, page by page from
// A to Z; TYPE a keyboard with the first recipes found under what is typed; FOUND all of them, page by page; LIST the
// ingredients, of which a finger picks those to buy; COOK the step, as large as it fits.
//
// What the sensor of ha-chefkoch says (the recipe on the stove and its step) comes in on_state. Pages of recipes and of
// ingredients are asked from Home Assistant when they are shown (tessera::send), so the screen holds one page of them.
//
// Every view draws with the same parts, made once in create(): a pool of keys, eight recipes and a few labels.
// layout() puts them where the view wants them and hides the rest.
class Kitchen : public tessera::Tile {
 public:
  explicit Kitchen(Chefkoch *plugin);
  ~Kitchen() override;
  void create(const tessera::TileContext &c) override;
  void on_state(JsonObjectConst data) override;
  void on_tick(uint32_t epoch) override;
  void on_theme() override;
  void on_tap() override;
  bool tap_repeats() override;
  // The answer to a question of this tile (Chefkoch::on_message); false when the question was not this tile's.
  bool answer(uint32_t re, bool ok, JsonObjectConst result);

 private:
  enum class View : uint8_t { BOOK, TYPE, FOUND, LIST, COOK };
  enum class Act : uint8_t {
    NONE, LETTER, PAGE, SEARCH, BOOK, TYPED, SPACE, ERASE, CLEAR, FIND, PICK, LIST_PAGE, SHOP, COOK, LIST,
    STEP_BACK, STEP_NEXT, TIMER_START, TIMER_STOP, TIMER_SEEN, END,
  };
  enum class Look : uint8_t { PLAIN, MAIN, FADED, ROW, PICKED, GROUP, FIELD };

  static constexpr int KEYS = 52;    // the keyboard with the keys on top is the most
  static constexpr int CARDS = 8;    // the most pictures a tile may have
  static constexpr int LINES = 18;   // ingredients on a page
  static constexpr int MOST_PICKS = 128;
  static constexpr size_t QUERY_BYTES = 40;

  struct Key {
    lv_obj_t *box = nullptr, *label = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
    Act act = Act::NONE;
    int arg = 0;
  };
  struct Card {
    lv_obj_t *box = nullptr, *picture = nullptr, *title = nullptr, *meta = nullptr;
    lv_obj_t *heart = nullptr, *heart_icon = nullptr;   // on a search: whether it is in the Kochbuch
    int x = 0, y = 0, w = 0, h = 0, heart_x = 0, heart_w = 0;   // heart_w 0: no heart to tap
  };
  struct Recipe {
    char id[24] = "", title[100] = "", image[16] = "", letter = 0;
    int minutes = 0;
    float rating = 0;
    bool own = false;
  };
  struct Line {
    char text[100] = "";
    int index = 0;
    bool group = false;
  };

  const char *text(const char *key) const;
  void show_view(View view);
  void layout();
  void head(const std::string &title);
  void head_key(Act act, const std::string &words, Look look);
  void head_timer();
  std::string clock_text() const;
  void foot(Act back, bool can_back, Act next, bool can_next, const std::string &middle);
  void layout_book();
  void layout_type();
  void layout_list();
  void layout_cook();
  void cards(int columns, int rows, int y, int h);
  Key &put(Act act, int arg, const std::string &words, int x, int y, int w, int h, Look look);
  void fit_body(int y, int h);

  uint32_t ask(const char *service, JsonDocument &request);
  void ask_recipes(int page, char letter = 0);
  void ask_lines(int page);
  void act(const Key &key);
  void open_recipe(const Recipe &recipe);
  void save_recipe(const Recipe &recipe);
  void say(const std::string &words);
  void press(const tessera::Text &button);
  bool run(const tessera::Text &script);
  bool sure(Act act);
  bool picked(int index) const { return index >= 0 && index < MOST_PICKS && (picks_[index / 32] >> (index % 32) & 1u); }
  int picks() const;

  Chefkoch *plugin_;
  int width_ = 0, height_ = 0, gap_ = 0, key_h_ = 0, right_ = 0;
  int columns_ = 4, rows_ = 2, list_columns_ = 2, list_rows_ = 9;
  bool small_ = false, dirty_ = true, body_dirty_ = true;
  View view_ = View::BOOK;

  // The parts.
  Key keys_[KEYS];
  int used_ = 0;
  Card cards_[CARDS];
  int cards_used_ = 0;
  lv_obj_t *title_{}, *middle_{}, *empty_{}, *body_{}, *track_{}, *bar_{};

  // The options.
  tessera::Text back_, next_, finish_, timer_start_, timer_stop_, list_;

  // The page of recipes shown (BOOK, TYPE and FOUND), and the one asked for.
  Recipe recipes_[CARDS];
  int recipes_used_ = 0, page_ = 1, pages_ = 1, total_ = 0, want_page_ = 1, book_page_ = 1;
  char letters_[32] = "";
  bool offline_ = false, have_page_ = false;
  uint32_t asked_recipes_ = 0, recipes_at_ = 0;
  tessera::Text query_;
  uint32_t search_at_ = 0;           // millis() when what is typed is searched, 0 for nothing to search

  // The ingredients.
  Line lines_[LINES];
  int lines_used_ = 0, list_page_ = 1, list_pages_ = 1, servings_ = 0;
  char lines_of_[24] = "";           // the recipe they belong to
  uint32_t asked_lines_ = 0, asked_load_ = 0, asked_shop_ = 0, asked_save_ = 0, asked_at_ = 0;
  char saving_[24] = "";             // the recipe on its way into the Kochbuch
  uint32_t picks_[MOST_PICKS / 32]{};

  // The recipe on the stove.
  bool chosen_ = false, cooking_ = false, last_ = false, known_ = false;
  char recipe_id_[24] = "", replace_[24] = "";   // the one tapped once, to take its place
  tessera::Text recipe_, words_;
  int step_ = 0, total_steps_ = 0, minutes_ = 0;

  // The timer: when it ends, and until when the page says that it did.
  uint32_t epoch_ = 0, timer_ends_ = 0, timer_done_ = 0;
  uint32_t timer_rests_ = 0;         // millis() when the key that starts one takes taps again, 0 for now
  int timer_key_ = -1;               // the key it shows in, -1 for none
  size_t timer_chars_ = 0;

  // A word for a moment, and a key that asks again before it acts.
  tessera::Text word_;
  uint32_t word_until_ = 0, sure_until_ = 0;
  Act sure_ = Act::NONE;
};

}  // namespace esphome::chefkoch
