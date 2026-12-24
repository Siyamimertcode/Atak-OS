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
    ("transparent", "transparent", """fill '#84aacc' roundrectangle 57,57 69,69 6,6
        stroke '#90b3df' stroke-width 13 line 66,66 86,86
        stroke '#e7f4ff' stroke-width 5 line 67,65 87,85
        stroke '#a0eaff' stroke-width 2 fill '#0475da' circle 40,40 79,40
        stroke white stroke-width 5 fill '#09b3f4' circle 40,40 75,40
        stroke none fill '#0481dc' path 'M 8,42 Q 34,59 72,35 A 32,32 0 0,1 8,42'
        fill white polygon 15,57 38,17 42,17 65,57 55,57 40,31 25,57
        polygon 29,48 45,48 49,55 25,55"""),
    ("515c80", "22283e", """fill '#fbb340' roundrectangle 50,50 78,78 6,6
        stroke white stroke-width 4 line 20,31 40,31 line 30,21 30,41 line 54,31 74,31
        line 22,56 38,72 line 22,72 38,56 line 56,60 72,60 line 56,68 72,68"""),
    ("ffffff", "d4e6ff", """fill '#f14963' rectangle 0,0 96,29
        fill white roundrectangle 24,10 31,21 3,3 roundrectangle 65,10 72,21 3,3"""),
    ("23b89e", "064867", """stroke '#9cfed5' stroke-width 5 fill none polyline 9,54 25,54 38,24 54,75 65,44 73,54 87,54"""),
    ("transparent", "transparent", """fill '#afcce9' polygon 13,23 83,23 76,90 20,90
        fill '#f5faff' polygon 15,24 81,24 73,87 22,87
        fill '#c8e3ff' polygon 69,26 81,26 73,87 63,87
        fill '#dbebff' roundrectangle 32,5 64,20 7,7
        fill white roundrectangle 7,14 89,24 5,5
        fill '#1581e8' polygon 31,48 44,28 52,28 62,44 53,48 47,38 40,53
        polygon 55,51 65,48 74,63 69,70 50,70 50,61 62,61
        polygon 43,74 27,74 22,66 30,53 39,57 34,65 43,65"""),
]

with Path(sys.argv[2]).open("wb") as out:
    for top, bottom, draw in icons:
        source = "xc:none" if top == "transparent" else f"gradient:#{top}-#{bottom}"
        data = check_output([sys.argv[1], "-size", "384x384", source,
                             "-draw", "scale 4,4 " + draw, "-resize", "64x64",
                             "-depth", "8", "rgba:-"])
        if len(data) != 64*64*4:
            raise ValueError("Unexpected tile dimensions")
        out.write(data)
