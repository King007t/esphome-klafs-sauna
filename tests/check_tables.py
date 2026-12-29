"""Compare the datapoint lists in __init__.py with datapoints.h (stdin: output of core_test)."""
from pathlib import Path
import sys

source = (Path(__file__).parent / "../components/klafs_baos/__init__.py").read_text()
lists = {}
exec(source[source.index("READABLE =") : source.index("def readable")], lists)
rows = [line.split()[1:] for line in sys.stdin if line.startswith("DP")]
assert rows, "no datapoints: core_test failed"
assert lists["READABLE"] == {int(i) for i, w in rows if w == "0"}
assert lists["WRITABLE"] == {int(i) for i, w in rows if w == "1"}
print("datapoint tables match:", len(rows))
