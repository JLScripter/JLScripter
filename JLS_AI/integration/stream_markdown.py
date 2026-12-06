"""Line-buffered terminal Markdown: bounded memory, no model escape sequences."""

import re


class StreamMarkdown:
    def __init__(self, stream, ansi=False):
        self.stream, self.ansi = stream, ansi
        self.buffer = ""
        self.code = False

    def _line(self, line, end="\n"):
        # Models cannot inject OSC/CSI or other terminal controls.
        line = re.sub(r"[\x00-\x08\x0b-\x1f\x7f-\x9f]", "", line)
        if line.lstrip().startswith("```"):
            self.code = not self.code
            self.stream.write(
                (
                    "\033[36m"
                    if self.ansi and self.code
                    else "\033[0m" if self.ansi else ""
                )
                + "\n"
            )
        else:
            if not self.code:
                heading=bool(re.match(r"^#{1,6}\s+",line))
                line = re.sub(r"^#{1,6}\s+", "", line)
                line = re.sub(
                    r"\*\*(.+?)\*\*|__(.+?)__",
                    lambda m: ("\033[1m" if self.ansi else "")
                    + (m[1] or m[2])
                    + ("\033[0m" if self.ansi else ""),
                    line,
                )
                line = re.sub(r"(?<!\*)\*([^*]+)\*(?!\*)", r"\1", line)
                line = re.sub(r"`([^`]+)`",lambda m:("\033[33m"+m[1]+"\033[0m") if self.ansi else m[1],line)
                if heading and self.ansi:line="\033[1;36m"+line+"\033[0m"
            elif self.ansi:
                line="\033[36m"+line+"\033[0m"
            self.stream.write(line + end)
        self.stream.flush()

    def feed(self, text):
        self.buffer += text
        while "\n" in self.buffer:
            line, self.buffer = self.buffer.split("\n", 1)
            self._line(line)
        if (
            not self.code
            and not self.buffer.lstrip().startswith("```")
            and " " in self.buffer
        ):
            end = self.buffer.rfind(" ") + 1
            part = self.buffer[:end]
            if part.count("**") % 2 == 0 and part.count("`") % 2 == 0:
                self._line(part, end="")
                self.buffer = self.buffer[end:]
        if len(self.buffer) > 4096:
            self._line(self.buffer)
            self.buffer = ""

    def finish(self):
        if self.buffer:
            self._line(self.buffer)
            self.buffer = ""
        if self.ansi:
            self.stream.write("\033[0m")
            self.stream.flush()
