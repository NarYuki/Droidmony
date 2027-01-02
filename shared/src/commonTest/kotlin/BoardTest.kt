package droidmony

import kotlin.test.*

class BoardTest {
    private val all = Board.wide(false).flatten()
    private fun key(label: String) = all.first { it.low == label }
    private class Hand {
        val events = mutableListOf<Pair<Int, Boolean>>()
        val board = Board { code, down -> events += code to down }
        fun check(vararg expected: Pair<Int, Boolean>) { assertEquals(expected.toList(), events); events.clear() }
    }

    @Test fun modifierRemainsHeldUntilLastFingerLifts() {
        val h = Hand(); val b = h.board
        b.press(5, key("Ctrl")); b.press(9, key("Ctrl"))
        b.press(7, key("c")); b.lift(7)
        h.check(29 to true, 46 to true, 46 to false)
        b.lift(5)
        assertTrue(b.on(Board.CTRL))
        h.check()
        b.press(3, key("v")); b.lift(3)
        h.check(47 to true, 47 to false)
        b.lift(9)
        h.check(29 to false)
        assertFalse(b.on(Board.CTRL))
    }

    @Test fun duplicateUntypedModifierTapCountsOnce() {
        val h = Hand(); val b = h.board
        b.press(1, key("⇧")); b.press(2, key("⇧")); b.lift(2); b.lift(1)
        assertTrue(b.upper); assertFalse(b.locked)
        h.check()
        b.press(0, key("a")); b.lift(0)
        h.check(42 to true, 30 to true, 30 to false, 42 to false)
        assertFalse(b.upper)
    }

    @Test fun overlappingOrdinaryKeyDoesNotReleaseEarlyOrRepeat() {
        val h = Hand(); val b = h.board
        b.press(5, key("a")); b.press(2, key("a"))
        h.check(30 to true)
        b.lift(5)
        h.check()
        b.lift(2)
        h.check(30 to false)
    }

    @Test fun resetReleasesEachGuestKeyOnce() {
        val h = Hand(); val b = h.board
        b.press(1, key("Alt")); b.press(3, key("Alt")); b.press(4, key("Tab")); b.press(5, key("Tab"))
        h.check(56 to true, 15 to true)
        b.reset()
        h.check(15 to false, 56 to false)
        for (id in listOf(1, 3, 4, 5)) b.lift(id)
        h.check()
        assertFalse(b.on(Board.ALT))
    }
}
