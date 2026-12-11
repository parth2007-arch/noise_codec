# installation guide

recommended compiler: MSYS2 UCRT64
zlib should already be setup before use

step 1: First ensure that the required libraries are installed in your device.
step 2: Clone the the repositary from github
        (git clone https://github.com/parth2007-arch/noise_codex.git)
step 3: Change directory to noise_codex.
        (cd noise_codex)
step 4: Compile the executable file.
        (g++ -std=c++17 -O3 -Wall -Wextra -isystem third_party src/main.cpp -o noise_codec.exe -lz -static)

VERIFICATION FOR INSTALLATION:
Run ./noise_codec.exe
it prints:-
    Usage:
    noise_codec encode <input_image> <output_noise.png> [seed]
    noise_codec decode <input_noise.png> <restored_image>