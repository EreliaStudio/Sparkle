#!/usr/bin/env python3
"""CLI wrapper for the Sparkle CI planning components."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ci.cli import main


if __name__ == "__main__":
    sys.exit(main())
