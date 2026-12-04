import pathlib, subprocess, tempfile
with tempfile.TemporaryDirectory() as d:
    subprocess.run(["build/state-test", str(pathlib.Path(d)/"state.db")],check=True)
