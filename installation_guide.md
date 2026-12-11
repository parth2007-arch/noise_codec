# installation guide

recommended compiler: MSYS2 UCRT64<br>
zlib should already be setup before use<br>

step 1: First ensure that the required libraries are installed in your device.<br>
step 2: Clone the the repositary from github<br>
        (git clone https://github.com/parth2007-arch/noise_codex.git)<br>
step 3: Change directory to noise_codex.<br>
        (cd noise_codex)<br>
step 4: Compile the executable file.<br>
        (g++ -std=c++17 -O3 -Wall -Wextra -isystem third_party src/main.cpp -o noise_codec.exe -lz -static)<br>

VERIFICATION FOR INSTALLATION:<br>
Run ./noise_codec.exe<br>
it prints:-<br>
    Usage:<br>
    noise_codec encode <input_image> <output_noise.png> [seed]<br>
    noise_codec decode <input_noise.png> <restored_image><br>