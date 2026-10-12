# Arquivos de mídia reais e determinísticos

Os arquivos são sintéticos, sem dados pessoais. Foram gerados pelo FFmpeg instalado no Windows para exercitar upload binário real, não renomear bytes para fingir outro formato.

- `tone.mp3`: seno de 440 Hz, 44.1 kHz, 0.3 s, MP3 libmp3lame a 64 kbps; `ffprobe` confirma codec `mp3`.
- `tone.wav`: seno de 440 Hz, 8 kHz, 0.3 s, WAV PCM 16-bit mono. Usado para provar manipulação por `#audio` e recusa honesta de WAV pela Cloud API.
- `image.png`: imagem azul de 64 × 64 pixels, codificada como PNG.
- `video.mp4`: quadro verde de 64 × 64 pixels com seno de 440 Hz, 0.3 s, H.264 + AAC; `ffprobe` confirma ambos os codecs.
- `document.txt`: documento UTF-8 de texto real.

O teste copia os bytes recebidos para `tests/build/whatsapp-media` e os compara com estes arquivos. Não precisa de FFmpeg instalado para rodar: o encoder foi usado apenas para produzir os assets.
