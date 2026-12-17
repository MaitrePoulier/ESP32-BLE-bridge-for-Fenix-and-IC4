import json, math, sys
# secant.py T dA mA dB mB out : nouvelle estimation en log(duty) à partir des deux derniers points
T = float(sys.argv[1])
L = lambda p: {int(k): v for k, v in json.load(open(p)).items()}
dA, mA, dB, mB = L(sys.argv[2]), L(sys.argv[3]), L(sys.argv[4]), L(sys.argv[5])
out = {}
for f in dB:
    xa, xb = math.log10(dA[f]), math.log10(dB[f]); ya, yb = mA[f]["dBA"], mB[f]["dBA"]
    if abs(xb - xa) > 0.02 and (yb - ya) / (xb - xa) > 3:
        s = (yb - ya) / (xb - xa)            # dB par décade de duty
    else:
        s = 12.0                             # pente typique observée
    x = xb + (T - yb) / s
    out[f] = int(max(8, min(4096, round(10 ** x))))
json.dump(out, open(sys.argv[6], "w"))
print(" ".join(f"{f}:{out[f]}" for f in sorted(out)))
