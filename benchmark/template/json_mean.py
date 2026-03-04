import json
import sys

data = json.load(open(sys.argv[1], encoding="utf-8"))
print(f"{data['results'][0]['mean']:.6f}")
