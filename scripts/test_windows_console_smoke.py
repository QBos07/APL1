#!/usr/bin/env python3
"""Terminal-emulator regression tests; runnable on Linux without pywinpty."""

import unittest

from smoke_windows_console import create_terminal_screen


class TerminalQueryTests(unittest.TestCase):
    def test_device_attributes_are_answered(self):
        replies = []
        _, stream = create_terminal_screen(replies.append)
        stream.feed("\x1b[c\x1b[0c")
        self.assertEqual(replies, ["\x1b[?6c", "\x1b[?6c"])

    def test_cursor_position_uses_actual_screen_position(self):
        replies = []
        _, stream = create_terminal_screen(replies.append)
        stream.feed("\x1b[7;12H\x1b[6n")
        self.assertEqual(replies, ["\x1b[7;12R"])

    def test_queries_survive_every_chunk_boundary(self):
        queries = "\x1b[c\x1b[6n"
        for split in range(len(queries) + 1):
            with self.subTest(split=split):
                replies = []
                _, stream = create_terminal_screen(replies.append)
                stream.feed(queries[:split])
                stream.feed(queries[split:])
                self.assertEqual(replies, ["\x1b[?6c", "\x1b[1;1R"])

    def test_startup_queries_do_not_prevent_first_frame(self):
        replies = []
        screen, stream = create_terminal_screen(replies.append)
        startup = (
            "\x1b[1t\x1b[c\x1b[?1004h\x1b[?9001h\x1b[?1003;1006h"
            "\x1b[?1049h\x1b[6n\x1b[>u\x1b[=27u"
            "\x1b]4;0;?\x1b\\\x1b]10;?\x1b\\\x1b]11;?\x1b\\"
            "\x1b[?u\x1b[?2026$p\x1b[14t\x1b[18t\x1b[c"
        )
        for character in startup:
            stream.feed(character)
        self.assertEqual(replies, ["\x1b[?6c", "\x1b[1;1R", "\x1b[?6c"])
        stream.feed("\x1b[H\x1b[2J Overview  Records  Settings  Help  About")
        self.assertTrue(screen.display[0].startswith(" Overview  Records"))

    def test_ordinary_output_does_not_repeat_replies(self):
        replies = []
        _, stream = create_terminal_screen(replies.append)
        stream.feed("\x1b[c")
        stream.feed("Welcome to apl1.")
        self.assertEqual(replies, ["\x1b[?6c"])


if __name__ == "__main__":
    unittest.main()
