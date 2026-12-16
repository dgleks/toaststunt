require 'test_helper'

# Built-in functions this fork adds on top of ToastStunt.

class TestForkBuiltins < Test::Unit::TestCase

  def test_that_strtrim_trims_a_character_from_either_or_both_ends
    run_test_as('programmer') do
      assert_equal 'x', _('strtrim("  x  ")')
      assert_equal 'a', _('strtrim("xxaxx", "x")')
      assert_equal 'x  ', _('strtriml("  x  ")')
      assert_equal '  x', _('strtrimr("  x  ")')
      assert_equal E_INVARG, _('strtrim("a", "xx")')
    end
  end

  def test_that_strpad_pads_to_a_width
    run_test_as('programmer') do
      assert_equal '  ab   ', _('strpad("ab", 7)')
      assert_equal '**ab***', _('strpad("ab", 7, "*")')
      assert_equal '000ab', _('strpadl("ab", 5, "0")')
      assert_equal 'ab   ', _('strpadr("ab", 5)')
      assert_equal 'abc', _('strpad("abc", 2)')
      assert_equal E_INVARG, _('strpad("ab", -1)')
      assert_equal E_INVARG, _('strpad("ab", 5, "")')
    end
  end

  def test_that_strpad_and_strescape_respect_max_string_concat
    run_test_as('wizard') do
      evaluate('add_property($server_options, "max_concat_catchable", 1, {player, "r"})')
      # 5000 is above the server's floor for max_string_concat (1021).
      evaluate('add_property($server_options, "max_string_concat", 5000, {player, "r"})')
      evaluate('load_server_options()')
      begin
        assert_equal 5000, _('length(strpad("x", 5000))')
        assert_equal E_QUOTA, _('strpad("x", 5001)')
        assert_equal E_QUOTA, _('strpadl("x", 200000000)')
        assert_equal E_QUOTA, _('strpadr("x", 9223372036854775807)')
        assert_equal 4000, _('length(strescape(strpad("", 2000, chr(9))))')
        assert_equal E_QUOTA, _('strescape(strpad("", 3000, chr(9)))')
      ensure
        evaluate('delete_property($server_options, "max_concat_catchable")')
        evaluate('delete_property($server_options, "max_string_concat")')
        evaluate('load_server_options()')
      end
    end
  end

  def test_that_strupper_and_strlower_change_case
    run_test_as('programmer') do
      assert_equal 'ABC DEF', _('strupper("abc Def")')
      assert_equal 'abc def', _('strlower("ABC Def")')
    end
  end

  def test_that_strescape_and_strunescape_round_trip
    run_test_as('wizard') do
      assert_equal 'a\\nb\\"q', _('strescape("a" + chr(10) + "b" + chr(34) + "q")')
      assert_equal 1, _('strunescape("a\\\\nb\\\\101") == "a" + chr(10) + "bA"')
      assert_equal 1, _('(s = "x" + chr(9) + chr(34) + "y") == strunescape(strescape(s))')
      assert_equal '\\', _('strunescape("\\\\")')
    end
  end

  def test_that_pluralize_inflects_words
    run_test_as('programmer') do
      {
        'dog' => 'dogs', 'box' => 'boxes', 'city' => 'cities', 'child' => 'children',
        'mouse' => 'mice', 'blouse' => 'blouses', 'knife' => 'knives', 'man' => 'men',
        'analysis' => 'analyses', 'person' => 'people', 'foot' => 'feet',
        'sheep' => 'sheep', 'fish' => 'fish', 'goldfish' => 'goldfish', 'rice' => 'rice',
        'Dog' => 'Dogs', 'DOG' => 'DOGS', '' => ''
      }.each do |singular, plural|
        assert_equal plural, _(%Q|pluralize("#{singular}", 2)|), "pluralize(#{singular.inspect}, 2)"
      end
      {
        'dogs' => 'dog', 'boxes' => 'box', 'cities' => 'city', 'children' => 'child',
        'mice' => 'mouse', 'knives' => 'knife', 'men' => 'man', 'analyses' => 'analysis',
        'people' => 'person', 'feet' => 'foot', 'sheep' => 'sheep', 'dog' => 'dog'
      }.each do |plural, singular|
        assert_equal singular, _(%Q|pluralize("#{plural}")|), "pluralize(#{plural.inspect})"
        assert_equal singular, _(%Q|pluralize("#{plural}", 1)|), "pluralize(#{plural.inspect}, 1)"
      end
    end
  end

  def test_that_format_time_and_parse_time_round_trip
    run_test_as('programmer') do
      assert_equal '', _('format_time("", 0)')
      assert_equal 1, _('typeof(format_time()) == STR')
      assert_equal 1, _('parse_time(format_time("%Y-%m-%d %H:%M:%S", 1700000000), "%Y-%m-%d %H:%M:%S") == 1700000000')
      assert_equal E_INVARG, _('parse_time("garbage", "%Y")')
    end
  end

  def test_that_parse_ordinal_splits_a_leading_ordinal
    run_test_as('programmer') do
      assert_equal [2, 'sword'], _('parse_ordinal("second sword")')
      assert_equal [2, 'sword'], _('parse_ordinal("2.sword")')
      assert_equal [3, 'sword'], _('parse_ordinal("3rd sword")')
      assert_equal [21, 'big sword'], _('parse_ordinal("twenty-first big sword")')
      assert_equal [0, 'sword'], _('parse_ordinal("sword")')
      assert_equal [0, ''], _('parse_ordinal("")')
      assert_equal [0, '99999999999.x'], _('parse_ordinal("99999999999.x")')
    end
  end

  def test_that_complex_match_matches_names_and_aliases
    run_test_as('programmer') do
      assert_equal ['sword', 'swan'], _('complex_match("sw", {"sword", "swan"})')
      # (one-element lists are compared in MOO; the harness unwraps them)
      assert_equal 1, _('complex_match("2nd sw", {"sword", "swan"}) == {"swan"}')
      assert_equal 1, _('complex_match("sword", {"sword", "swordfish"}) == {"sword"}')
      assert_equal 1, _('complex_match("red sw", {{"red sword"}, {"blue sword"}}) == {{"red sword"}}')
      assert_equal 1, _('complex_match("", {"a"}) == {}')
      assert_equal E_INVARG, _('complex_match("x", {})')
      assert_equal E_INVARG, _('complex_match("x", {1})')
      assert_equal E_INVARG, _('complex_match("x", {#0}, {"x", "y"})')
      assert_equal 1, _('complex_match("x", {#0}, {"x"}) == {#0}')
    end
  end

  def test_that_all_contents_is_recursive
    run_test_as('wizard') do
      assert_equal 1, simplify(command('; a = create($nothing); b = create($nothing); c = create($nothing); move(b, a); move(c, b); return all_contents(a) == {b, c};'))
      assert_equal E_INVIND, _('all_contents(#-1)')
    end
  end

  def test_that_waifs_and_anons_are_wizard_only
    run_test_as('programmer') do
      assert_equal E_PERM, _('waifs()')
      assert_equal E_PERM, _('anons()')
    end
    run_test_as('wizard') do
      assert_equal 1, _('typeof(waifs()) == LIST')
      assert_equal E_INVARG, _('waifs(toobj(999999))')
      assert_equal 1, simplify(command('; p = create($nothing); a = create(p, 1); return anons(p) == {a} && a in anons();'))
      assert_equal E_INVARG, _('anons(toobj(999999))')
    end
  end

  def test_that_tokenize_input_tokenizes
    run_test_as('wizard') do
      assert_equal 1, _('tokenize_input(player, "hello") == {["content" -> "hello", "type" -> "TEXT"]}')
      assert_equal 1, simplify(command('; t = tokenize_input(player, "nods. \\"Hi there\\" .wave"); return t[2]["type"] == "SPEECH" && t[2]["content"] == "Hi there" && t[3]["type"] == "VERB";'))
      # An unclosed quote still produces the speech token.
      assert_equal 1, simplify(command('; t = tokenize_input(player, "\\"unfinished"); return t[$]["type"] == "SPEECH" && t[$]["content"] == "unfinished";'))
      # #123 becomes a target only when it names a valid object.
      assert_equal 1, _('tokenize_input(player, "#0 waves", {player})[1]["target"] == #0')
      assert_equal 0, _('"target" in mapkeys(tokenize_input(player, "#99999 waves", {player})[1])')
      assert_equal 0, _('"target" in mapkeys(tokenize_input(player, "#99999999999999999999 waves", {player})[1])')
      assert_equal E_INVARG, _('tokenize_input(player, "x", {1})')
      assert_equal E_INVARG, _('tokenize_input(player, "x", {player}, {"a", "b"})')
    end
  end

end
