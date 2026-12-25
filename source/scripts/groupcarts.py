#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      groupcarts.py
#       Purpose :   Put the .ti8 cartridges in about ten folders by the first letter of their
#                   titles (A-C, D-G ...), so the loader (the menu) has short lists.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       groupcarts.py <directory of .ti8 files> [-n] [-f <folders>]
#
#       Moves each .ti8 in the directory into a folder there ; -n only shows what it would do,
#       -f the number of folders (10). A letter is never split ; the cuts between letters
#       make the largest folder as small as it can be. Titles starting with a digit go with A.
#
# *******************************************************************************************
# *******************************************************************************************

import os, sys

def title(name):
    """The title : the file's name before its first ' (' (or .ti8)."""
    return name[:-4].split(" (")[0]

def letter(name):
    c = title(name)[0].upper()
    return c if "A" <= c <= "Z" else "A"

def main():
    args = sys.argv[1:]
    show = "-n" in args
    folders = 10
    if "-f" in args:
        folders = int(args[args.index("-f") + 1])
        del args[args.index("-f"):args.index("-f") + 2]
    directory = [a for a in args if a != "-n"][0]
    names = sorted((n for n in os.listdir(directory) if n.lower().endswith(".ti8")),
                   key=lambda n: (letter(n), title(n).upper()))
    letters = sorted(set(letter(n) for n in names))                                 # Cut between letters so that
    count = [sum(1 for n in names if letter(n) == c) for c in letters]              # the largest folder is as small
    k = min(folders,len(letters))                                                   # as it can be.
    INF = float("inf")
    best = [[INF] * (k + 1) for _ in range(len(letters) + 1)]                       # best[i][j] : letters[:i] in j
    cut = [[0] * (k + 1) for _ in range(len(letters) + 1)]                          # folders, the largest's size.
    best[0][0] = 0
    for i in range(1, len(letters) + 1):
        for j in range(1, k + 1):
            for m in range(j - 1, i):
                size = max(best[m][j - 1], sum(count[m:i]))
                if size < best[i][j]:
                    best[i][j], cut[i][j] = size, m
    bounds, i = [], len(letters)
    for j in range(k, 0, -1):
        bounds.append((cut[i][j], i))
        i = cut[i][j]
    parts = [[n for n in names if letter(n) in letters[m:i]] for m, i in reversed(bounds)]
    for part in parts:
        first, last = letter(part[0]), letter(part[-1])
        folder = first if first == last else "{0}-{1}".format(first, last)
        print("{0:4} {1}".format(len(part), folder))
        if show:
            continue
        os.makedirs(os.path.join(directory, folder), exist_ok=True)
        for n in part:
            os.replace(os.path.join(directory, n), os.path.join(directory, folder, n))

if __name__ == "__main__":
    main()
