"""Run one CTest shard with the oracle's usual seeds and batch size."""

if __name__ == "__main__":
    import sys
    from pathlib import Path

    # Replace the script directory so dis.py cannot shadow Python's dis.
    sys.path[0] = str(Path(__file__).resolve().parents[2])
    from scripts import spec_oracle
    from tests import spec_models

    # Interleave the registry so neighbouring models (often similarly
    # expensive) spread across workers. Keep each backend probe and all
    # seeds of a model together.
    models = [*spec_models.all_models(), *spec_models.all_geometry_models()]
    shard, count = map(int, sys.argv[2:4])
    if not 1 <= shard <= count <= len(models):
        raise SystemExit(f"invalid spec model shard {shard} of {count}")
    sys.argv[2:4] = ["--jobs", "1", "--models", ",".join(models[shard - 1::count])]
    raise SystemExit(spec_oracle.main())
