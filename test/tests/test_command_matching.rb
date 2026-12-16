require 'test_helper'

# How the command parser matches the direct and indirect object strings
# against the objects around the player.

class TestCommandMatching < Test::Unit::TestCase

  def teardown
    run_test_as('wizard') do
      evaluate('delete_property($server_options, "match_mode")')
      evaluate('load_server_options()')
    end
  end

  # A room holding the player and the named things, plus a `probe any any
  # any' verb on the player that prints what dobj and iobj matched.  The room
  # is a child of the player's starting room so it inherits the `eval' verb
  # the test harness relies on.
  def setup_room(*names)
    room = create(here)
    move(player, room)
    things = names.map do |name|
      thing = create(:nothing)
      set(thing, 'name', name)
      move(thing, room)
      thing
    end
    add_verb(player, [player, 'xd', 'probe'], ['any', 'any', 'any'])
    set_verb_code(player, 'probe') do |vc|
      vc << %Q|notify(player, toliteral({dobj, iobj}));|
    end
    things
  end

  def probe(args)
    command("probe #{args}")
  end

  def test_that_words_match_names_by_prefix_and_in_any_order
    run_test_with_prefix_and_suffix_as('wizard') do
      sword, box = setup_room('red sword', 'wooden box')
      assert_equal "{#{sword}, #{box}}", probe('red sword in wooden box')
      assert_equal "{#{sword}, #{box}}", probe('sw in box')
      assert_equal "{#{sword}, #{box}}", probe('sword red in wood')
      assert_equal "{#{sword}, #-1}", probe('sword')
    end
  end

  def test_that_aliases_ordinals_and_failures_are_handled
    run_test_with_prefix_and_suffix_as('wizard') do
      red, blue = setup_room('red sword', 'blue sword')
      add_property(red, 'aliases', ['blade'], [player, 'r'])
      assert_equal "{#{red}, #-1}", probe('blade')
      assert_equal "{#{blue}, #-1}", probe('2nd sword')
      assert_equal "{#{red}, #-1}", probe('first sword')
      assert_equal "{#-2, #-1}", probe('sword')
      assert_equal "{#-3, #-1}", probe('spoon')
    end
  end

  def test_that_match_mode_1_asks_each_object_for_its_aliases_once_per_command
    run_test_with_prefix_and_suffix_as('wizard') do
      evaluate('add_property($server_options, "match_mode", 1, {player, "r"})')
      evaluate('load_server_options()')

      kind = create(:nothing)
      add_property(kind, 'calls', 0, [player, 'rw'])
      add_property(kind, 'code', '', [player, 'rw'])
      add_verb(kind, [player, 'xd', 'aliases'], ['this', 'none', 'this'])
      set_verb_code(kind, 'aliases') do |vc|
        vc << %Q|#{kind}.calls = #{kind}.calls + 1;|
        vc << %Q|return {this.code};|
      end

      thing, other = setup_room('thing', 'other')
      [[thing, 'alpha'], [other, 'beta']].each do |obj, code|
        evaluate("chparent(#{obj}, #{kind})")
        set(obj, 'code', code)
      end

      assert_equal "{#{thing}, #{other}}", probe('alpha in beta')

      # `count' reports how many :aliases calls matching its own command made
      # (every command is matched, `;' evals included, so the counter is read
      # and reset by the command's verb rather than by an eval).
      add_verb(player, [player, 'xd', 'count'], ['any', 'any', 'any'])
      set_verb_code(player, 'count') do |vc|
        vc << %Q|notify(player, toliteral({dobj, iobj, #{kind}.calls}));|
        vc << %Q|#{kind}.calls = 0;|
      end
      command('count alpha in beta')
      # One call per object, even though both dobj and iobj were matched.
      assert_equal "{#{thing}, #{other}, 2}", command('count alpha in beta')
    end
  end

end
