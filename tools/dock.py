"""Draw the native dock icon atlas at 4x resolution using ImageMagick."""
from pathlib import Path
from subprocess import check_output
import sys

icons = [
    ("455774", "0a1222", """fill none stroke '#abe3ff' stroke-width 5 polyline 21,29 38,46 21,63
        stroke white line 45,65 72,65"""),
    ("55dbff", "0868e9", """fill '#1269cb' roundrectangle 12,25 84,75 8,8
        fill white roundrectangle 12,22 46,48 8,8 roundrectangle 12,28 84,73 8,8
        fill '#c1ecff' roundrectangle 12,36 84,74 8,8"""),
    ("ffcc3b", "ff8a12", """fill white roundrectangle 15,16 81,80 9,9
        fill '#ffdc59' rectangle 15,29 81,37
        stroke '#91b1c6' stroke-width 3 line 26,47 70,47 line 26,58 70,58 line 26,69 54,69"""),
    ("60e395", "038672", """fill none stroke white stroke-width 11 path 'M 17,68 L 55,68 Q 80,68 78,54 Q 78,44 61,44 L 39,44 Q 17,44 21,31 Q 23,21 42,21 L 56,21'
        stroke none fill white roundrectangle 46,11 75,31 9,9 fill '#057062' circle 64,19 67,19"""),
    ("abbdd7", "455778", """stroke white stroke-width 4 line 17,26 79,26 line 17,48 79,48 line 17,70 79,70
        stroke '#465c7a' stroke-width 3 fill white circle 35,26 44,26 circle 62,48 71,48 circle 39,70 48,70"""),
    ("30cadf", "1834aa", """fill none stroke white stroke-width 7 circle 41,40 69,40
        stroke '#aeffff' stroke-width 10 line 62,61 79,78
        stroke none fill '#aeffff' circle 79,78 84,78
        fill white polygon 21,54 41,20 61,54 51,54 41,36 31,54
        fill '#8cffff' polygon 36,54 41,45 46,54"""),
    ("515c80", "22283e", """fill '#fbb340' roundrectangle 50,50 78,78 6,6
        stroke white stroke-width 4 line 20,31 40,31 line 30,21 30,41 line 54,31 74,31
        line 22,56 38,72 line 22,72 38,56 line 56,60 72,60 line 56,68 72,68"""),
    ("ffffff", "d4e6ff", """fill '#f14963' rectangle 0,0 96,29
        fill white roundrectangle 24,10 31,21 3,3 roundrectangle 65,10 72,21 3,3"""),
    ("23b89e", "064867", """stroke '#9cfed5' stroke-width 5 fill none polyline 9,54 25,54 38,24 54,75 65,44 73,54 87,54"""),
]

with Path(sys.argv[2]).open("wb") as out:
    for top, bottom, draw in icons:
        data = check_output([sys.argv[1], "-size", "384x384", f"gradient:#{top}-#{bottom}",
                             "-draw", "scale 4,4 " + draw, "-resize", "52x52",
                             "-depth", "8", "rgb:-"])
        assert len(data) == 52*52*3
        out.write(data)
