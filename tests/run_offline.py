import pathlib
import subprocess
import tempfile
with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d)
    subprocess.run(["build/offline-test", str(p/"library.db"), str(p/"facts.db")], check=True)
