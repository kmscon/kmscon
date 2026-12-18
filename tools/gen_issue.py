#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
#
# Generates scripts/issue.d/kmscon.issue: an issue file to showcase kmscon,
# with a rainbow banner, the information the issue escapes give (see
# issue(5)), and the main keyboard shortcuts. It uses 24-bit colors, emojis
#
# usage: gen_issue.py OUTPUT

import colorsys
import sys

BANNER = """
██
██  ▄█▀ ██▀▀██▀▀██  ▄█▀▀▀▀▀  ▄█▀▀▀▀▀  ▄█▀▀▀▀█▄ ██▀▀▀▀█▄
██▀▀█▄  ██  ██  ██   ▀▀▀▀▀█▄ ██       ██    ██ ██    ██
▀▀   ▀▀ ▀▀  ▀▀  ▀▀   ▀▀▀▀▀▀   ▀▀▀▀▀▀   ▀▀▀▀▀▀  ▀▀    ▀▀
"""

def esc(sgr):
    """An SGR sequence, with the \\e escape of issue files"""
    return "\\e[" + sgr + "m"


def fg(r, g, b):
    return esc(f"38;2;{r};{g};{b}")


RESET = esc("0")
BOLD = esc("1")
DIM = esc("2")


def rainbow(x, light=0.6):
    r, g, b = colorsys.hls_to_rgb(x * 0.83, light, 1.0)
    return int(r * 255), int(g * 255), int(b * 255)


def banner():
    """The word in half blocks: 2 pixel rows per line, and a rainbow from
    left to right"""
    lines = BANNER.splitlines()
    width = max(len(line) for line in lines)
    out = []

    for l in lines:
        last = None
        line = ""
        for x, ch in enumerate(l):
            if ch != " ":
                color = rainbow(x / width)
                if color != last:
                    line += fg(*color)
                    last = color
            line += ch
        out.append(line)
    return out, width


def rule(width):
    """A thin line with the rainbow"""
    out = "".join(fg(*rainbow(x / width, 0.45)) + "━" for x in range(width))
    return out + RESET


LABEL = fg(150, 160, 190)
VALUE = BOLD + fg(255, 255, 255)
SECTIONS = {
    "System": (255, 121, 198),
    "Network": (139, 233, 253),
    "Session": (80, 250, 123),
    "Keys": (189, 147, 249),
}


def section(name, emoji):
    r, g, b = SECTIONS[name]
    return f"{fg(r, g, b)}▌{RESET} {emoji} {BOLD}{fg(r, g, b)}{name}{RESET}"


def item(emoji, label, value):
    return f"  {emoji}  {LABEL}{label:<10}{RESET} {VALUE}{value}{RESET}"


def key(k):
    """A key cap"""
    return f"[{DIM} {k} {RESET}]"


def main():
    lines, width = banner()
    out = lines + [""]
    out.append(rule(width))

    out.append(section("System", "💻"))
    # the distro name in its own color, from ANSI_COLOR
    out.append(f"  🐧  {LABEL}{'OS':<10}{RESET} {BOLD}\\e[\\S{{ANSI_COLOR}}m\\S{RESET}"
               f"  {LABEL}⏳ until \\S{{SUPPORT_END}}{RESET}")
    out.append(item("🧬", "Kernel", f"\\s \\r {RESET}{LABEL}on{RESET} {VALUE}\\m"))
    out.append(item("🔨", "Build", "\\v"))

    out.append(section("Network", "🌐"))
    out.append(item("🏠", "Host", f"\\n {RESET}{LABEL}@{RESET} {VALUE}\\o"))
    out.append(item("📡", "IP", f"\\4 {RESET}{LABEL}·{RESET} {VALUE}\\6"))

    out.append(section("Session", "🕒"))
    out.append(item("📅", "Date", f"\\d \\t {RESET}{LABEL}on{RESET} {VALUE}\\l"))

    out.append(section("Keys", "⌨ "))
    out.append(f"      {LABEL}Zoom{RESET}  🔍 {key('⌃+')} {key('⌃-')}\t"
               f"{LABEL}Rotate{RESET}  🔄 {key('❖ +')} {key('❖ -')}")
    out.append(f"      {LABEL}Lock{RESET}  🔒 {key('❖ L')}\t"
               f"{LABEL}Scroll{RESET}  ↕ {key('⇧PgUp')} {key('⇧PgDn')}")
    out.append(rule(width))
    out.append("")

    out = [("   " + l).rstrip() for l in out]
    with open(sys.argv[1], "w") as f:
        f.write(RESET + "\n".join(out) + "\n")


if __name__ == "__main__":
    main()
