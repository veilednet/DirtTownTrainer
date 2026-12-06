@echo off
rem Waits for Dirt Town to start, then loads the trainer. Run it, then launch the game from Steam.
python "%~dp0inject.py" --wait
pause
