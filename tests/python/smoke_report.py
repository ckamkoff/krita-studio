"""Print the smoke-test results as a table; exit 1 unless everything passed."""
import json
import os
import sys

try:
    d = json.load(open(sys.argv[1]))
except OSError as e:
    sys.exit("no results: %s" % e)
rows = ["| | Plugin | Test | Notes |", "|---|---|---|---|"]
for r in d["results"]:
    why = (r["why"].strip().splitlines() or [""])[-1]
    rows.append("| %s | %s | %s | %s |" % (r["status"], r["plugin"], r["test"], "; ".join([why] * bool(why) + r["notes"])))
    if r["status"] == "FAIL":
        print("---- %s\n%s\n%s" % (r["plugin"], r["why"], "\n".join(r["errors"])))
text = "### Plugins in Krita %s, Python %s\n%s\n" % (d["krita"], d["python"].split()[0], "\n".join(rows))
print(text)
if os.environ.get("GITHUB_STEP_SUMMARY"):
    open(os.environ["GITHUB_STEP_SUMMARY"], "a").write(text)
if not d["finished"]:
    sys.exit("the run did not finish")
sys.exit(any(r["status"] == "FAIL" for r in d["results"]))
