#!/usr/bin/env python3
"""
Mafia II DE Probe Launcher
Launches the game with probe DLL, redirected folders, and optional bot input.
"""

import os
import sys
import json
import time
import signal
import subprocess
import threading
import shutil
from pathlib import Path
from typing import Optional, List, Dict, Any
from dataclasses import dataclass, asdict
import argparse

# Generated bot templates are written under local/, which the repository
# ignores, so running the launcher never leaves files in the working tree.
REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_OUT_DIR = REPO_ROOT / 'local' / 'mafia2de' / 'bots'


@dataclass
class LaunchConfig:
    game_exe: str
    test_root: str
    probe_dll: str
    redirect_documents: bool = True
    redirect_appdata: bool = True
    headless: bool = False
    bot_script: Optional[str] = None
    log_dir: str = "logs"   # relative to the test root unless absolute
    extra_env: Dict[str, str] = None


class ProbeLauncher:
    def __init__(self, config: LaunchConfig):
        self.config = config
        self.process: Optional[subprocess.Popen] = None
        self.running = False
        log_dir = Path(config.log_dir)
        if not log_dir.is_absolute():
            log_dir = Path(config.test_root) / log_dir
        self.log_dir = log_dir
        self.log_dir.mkdir(parents=True, exist_ok=True)

    def prepare_environment(self) -> Dict[str, str]:
        """Prepare environment variables for isolated launch."""
        env = os.environ.copy()
        test_root = Path(self.config.test_root)

        if self.config.redirect_documents:
            docs = test_root / "redirected" / "Documents"
            docs.mkdir(parents=True, exist_ok=True)
            env["PROBE_REDIRECT_DOCS"] = str(docs)

        if self.config.redirect_appdata:
            appdata = test_root / "redirected" / "AppData"
            appdata.mkdir(parents=True, exist_ok=True)
            env["PROBE_REDIRECT_APPDATA"] = str(appdata)

        # Force probe DLL loading
        env["PROBE_DLL_PATH"] = self.config.probe_dll
        env["PROBE_TEST_ROOT"] = str(test_root)

        if self.config.extra_env:
            env.update(self.config.extra_env)

        return env

    def prepare_bot_input(self) -> Optional[Path]:
        """Prepare virtual XInput bot script if provided."""
        if not self.config.bot_script:
            return None

        bot_path = Path(self.config.bot_script)
        if not bot_path.exists():
            print(f"Bot script not found: {bot_path}")
            return None

        # Copy to test root for probe to read
        target = Path(self.config.test_root) / "bot_input.txt"
        shutil.copy2(bot_path, target)
        print(f"Bot script copied to {target}")
        return target

    def launch(self) -> bool:
        """Launch the game with probe."""
        exe_path = Path(self.config.game_exe)
        if not exe_path.exists():
            print(f"Game exe not found: {exe_path}")
            return False

        probe_dll = Path(self.config.probe_dll)
        if not probe_dll.exists():
            print(f"Probe DLL not found: {probe_dll}")
            return False

        # Prepare bot input
        self.prepare_bot_input()

        # Environment
        env = self.prepare_environment()

        # Working directory = game directory
        cwd = exe_path.parent

        print(f"Launching {exe_path.name}...")
        print(f"  Working dir: {cwd}")
        print(f"  Probe DLL: {probe_dll}")
        print(f"  Test root: {self.config.test_root}")

        # Log file
        log_file = self.log_dir / f"launch_{int(time.time())}.log"
        log_handle = open(log_file, 'w')

        try:
            self.process = subprocess.Popen(
                [str(exe_path)],
                cwd=str(cwd),
                env=env,
                stdout=log_handle,
                stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if sys.platform == 'win32' else 0
            )
            self.running = True
            print(f"Process started (PID: {self.process.pid})")
            print(f"Logs: {log_file}")
            return True
        except Exception as e:
            print(f"Failed to launch: {e}")
            log_handle.close()
            return False

    def wait(self, timeout: Optional[float] = None) -> int:
        """Wait for process to exit."""
        if not self.process:
            return -1
        try:
            return self.process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            return -2

    def terminate(self):
        """Terminate the game process."""
        if self.process and self.running:
            print("Terminating game process...")
            if sys.platform == 'win32':
                self.process.send_signal(signal.CTRL_BREAK_EVENT)
            else:
                self.process.terminate()
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
            self.running = False

    def is_running(self) -> bool:
        if not self.process:
            return False
        return self.process.poll() is None


class BotScriptGenerator:
    """Generates bot input scripts for automated testing.

    The timings are **not** known yet. The game has never been run under
    this launcher, so every duration here is a placeholder that has to be
    measured against a real session before a script means anything. The
    generator therefore emits a template with the structure of the script
    and explicit `unknown` markers, not a script that pretends to work.
    """

    @staticmethod
    def generate_chapter_replay(chapter: int, output: Path):
        """Emit a template for loading Chapter Replay and selecting a chapter."""
        script = f"""# Mafia II DE bot script template - Chapter Replay {chapter}
# Format: timestamp_ms, action, params
# Actions: WAIT, PRESS, RELEASE
#
# Every timestamp below is UNKNOWN: it has to be measured by watching a
# real session. Replace each `unknown` with the measured millisecond
# offset before this script is used.
#
# Steps to measure:
#   1. the splash / logo screen until the first input is accepted
#   2. the main menu, and where "Continue" sits
#   3. the pause menu, and where "Story" sits
#   4. the story menu, and where "Chapter Replay" sits
#   5. the chapter list, how many DOWN presses reach chapter {chapter}
#   6. the loading screen, and where "Continue" sits
#   7. how long the chapter intro plays

0, WAIT, unknown            # splash screen
unknown, PRESS, A           # dismiss the first prompt
unknown, RELEASE, A
unknown, WAIT, unknown      # main menu
unknown, PRESS, A           # Continue
unknown, RELEASE, A
unknown, WAIT, unknown
unknown, PRESS, DOWN        # pause menu -> Story
unknown, RELEASE, DOWN
unknown, WAIT, unknown
unknown, PRESS, A           # Story
unknown, RELEASE, A
unknown, WAIT, unknown
unknown, PRESS, A           # Chapter Replay
unknown, RELEASE, A
unknown, WAIT, unknown
# {chapter - 1} DOWN presses to reach chapter {chapter}
unknown, PRESS, DOWN
unknown, RELEASE, DOWN
unknown, WAIT, unknown
unknown, PRESS, A           # select the chapter
unknown, RELEASE, A
unknown, WAIT, unknown      # loading screen
unknown, PRESS, A           # Continue
unknown, RELEASE, A
unknown, WAIT, unknown      # chapter intro
"""
        output.write_text(script)
        print(f'Generated bot script template: {output}')

    @staticmethod
    def generate_full_playthrough(output: Path):
        """Emit a template for a full playthrough.

        The chapter list is not known yet either: the game has 20 chapters
        on the disc, but which ones are reachable and in what order has
        not been measured.
        """
        script = ('# Full playthrough bot script template\n'
                  '# Chapter list: unknown - not measured yet\n'
                  '# Format: timestamp_ms, action, params\n\n')
        for ch in range(1, 21):
            script += (f'# Chapter {ch}\n'
                       f'unknown, WAIT, unknown\n'
                       f'unknown, PRESS, A\n'
                       f'unknown, RELEASE, A\n\n')
        output.write_text(script)
        print(f'Generated bot script template: {output}')


def main():
    test_copy = os.environ.get('MAFIA2DE_TEST_COPY', 'D:/Mafia2DE_test')
    parser = argparse.ArgumentParser(description="Mafia II DE Probe Launcher")
    parser.add_argument("--exe",
                        default=f"{test_copy}/pc/Mafia II Definitive Edition.exe",
                        help="Path to game executable")
    parser.add_argument("--test-root", default=test_copy,
                        help="Test root directory")
    parser.add_argument("--probe", default=f"{test_copy}/pc/version.dll",
                        help="Path to probe DLL")
    parser.add_argument("--bot", help="Bot script file")
    parser.add_argument("--headless", action="store_true", help="Run headless (no window)")
    parser.add_argument("--timeout", type=int, default=300, help="Timeout in seconds")
    parser.add_argument("--gen-bot", type=int, metavar="CHAPTER",
                        help="Generate a bot script template for a chapter")
    parser.add_argument("--gen-bot-all", action="store_true",
                        help="Generate a full playthrough template")
    parser.add_argument("--out-dir", default=DEFAULT_OUT_DIR,
                        help="where to write generated bot templates")

    args = parser.parse_args()

    if args.gen_bot:
        out = Path(args.out_dir) / f"bot_chapter_{args.gen_bot}.txt"
        out.parent.mkdir(parents=True, exist_ok=True)
        BotScriptGenerator.generate_chapter_replay(args.gen_bot, out)
        return

    if args.gen_bot_all:
        out = Path(args.out_dir) / "bot_full.txt"
        out.parent.mkdir(parents=True, exist_ok=True)
        BotScriptGenerator.generate_full_playthrough(out)
        return

    config = LaunchConfig(
        game_exe=args.exe,
        test_root=args.test_root,
        probe_dll=args.probe,
        bot_script=args.bot,
        headless=args.headless
    )

    launcher = ProbeLauncher(config)

    def signal_handler(sig, frame):
        print("\nShutdown signal received...")
        launcher.terminate()
        sys.exit(0)

    signal.signal(signal.SIGINT, signal_handler)
    signal.signal(signal.SIGTERM, signal_handler)

    if launcher.launch():
        print(f"Waiting up to {args.timeout}s for game to exit...")
        result = launcher.wait(args.timeout)
        if result == -2:
            print("Timeout reached, terminating...")
            launcher.terminate()
        else:
            print(f"Game exited with code: {result}")
    else:
        print("Launch failed")
        sys.exit(1)


if __name__ == "__main__":
    main()