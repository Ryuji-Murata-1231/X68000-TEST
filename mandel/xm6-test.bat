echo off
mandel -0.5 0 1.1 64 2
echo NORMAL_EXIT_RETURNED
pause
mandel 0 0 1 500 2
echo ESC_EXIT_RETURNED
