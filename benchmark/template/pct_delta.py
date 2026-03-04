import sys

baseline = float(sys.argv[1])
obfuscated = float(sys.argv[2])
if baseline == 0:
    print("0.00")
else:
    print(f"{((obfuscated - baseline) / baseline) * 100:.2f}")
