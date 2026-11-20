# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>
"""Small ASCII screen observer for the terminal integration tests."""
import re


class Screen:
    def __init__(self):
        self.cells = {}
        self.row = self.col = 0
        self.pending = b""
        self.last = " "

    def feed(self, data):
        data = self.pending + data
        self.pending = b""
        while data:
            if data.startswith((b"\x1b]", b"\x1bP")):
                ends = [i for i in (data.find(b"\x07", 2), data.find(b"\x1b\\", 2)) if i >= 0]
                if not ends:
                    self.pending = data
                    break
                end = min(ends)
                data = data[end + (1 if data[end] == 7 else 2):]
            elif data.startswith(b"\x1b["):
                match = re.match(rb"\x1b\[([0-?]*)([ -/]*)([@-~])", data)
                if not match:
                    self.pending = data
                    break
                params = match[1].decode()
                key = chr(match[3][0])
                values = [int(v or 0) for v in params.split(";")] if not params.startswith(("?", ">", "<", "=")) else []
                n = (values[0] or 1) if values else 1
                if key in ("H", "f"):
                    self.row = max(0, n - 1)
                    self.col = max(0, (values[1] or 1) - 1) if len(values) > 1 else 0
                elif key == "G":
                    self.col = n - 1
                elif key == "d":
                    self.row = n - 1
                elif key == "A":
                    self.row = max(0, self.row - n)
                elif key == "B":
                    self.row += n
                elif key == "C":
                    self.col += n
                elif key == "D":
                    self.col = max(0, self.col - n)
                elif key == "J":
                    mode = values[0] if values else 0
                    if mode == 2:
                        self.cells.clear()
                    else:
                        for cell in list(self.cells):
                            if (mode == 0 and cell >= (self.row, self.col)) or (mode == 1 and cell <= (self.row, self.col)):
                                del self.cells[cell]
                elif key == "K":
                    mode = values[0] if values else 0
                    for cell in list(self.cells):
                        if cell[0] == self.row and (mode == 2 or (cell[1] >= self.col if mode == 0 else cell[1] <= self.col)):
                            del self.cells[cell]
                elif key in ("P", "@"):
                    previous = dict(self.cells)
                    for col in range(self.col, 160):
                        source = col + n if key == "P" else col - n
                        self.cells[self.row, col] = previous.get((self.row, source), " ") if source >= self.col else " "
                elif key == "X":
                    for col in range(self.col, self.col + n):
                        self.cells[self.row, col] = " "
                elif key == "b":
                    for _ in range(n):
                        self.cells[self.row, self.col] = self.last
                        self.col += 1
                data = data[match.end():]
            elif data.startswith(b"\x1b"):
                length = 3 if data[1:2] in (b"(", b")") else 2
                if len(data) < length:
                    self.pending = data
                    break
                data = data[length:]
            else:
                char, data = data[0], data[1:]
                if char == 13:
                    self.col = 0
                elif char == 10:
                    self.row += 1
                elif char == 8:
                    self.col = max(0, self.col - 1)
                elif 32 <= char < 127:
                    self.last = chr(char)
                    self.cells[self.row, self.col] = self.last
                    self.col += 1

    def close_button(self, title):
        for row in sorted({cell[0] for cell in self.cells}):
            text = "".join(self.cells.get((row, col), " ") for col in range(160))
            if title in text and " x " in text:
                return text.rindex(" x ") + 2, row + 1
        raise AssertionError(f"Close button for {title!r} is not visible")

    def text(self):
        rows = ["".join(self.cells.get((row, col), " ") for col in range(160)).rstrip() for row in range(60)]
        return "\n".join(rows).strip().encode()
