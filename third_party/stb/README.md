# stb image dependencies

Vendored from `nothings/stb` commit `2c980bb59875b0d32144a71867fbdebb2f77cd20`.

- `stb_image.h` 2.30: PNG, JPEG and BMP decoding.
- `stb_image_write.h` 1.16: PNG, JPEG and BMP encoding.

Both headers contain their public-domain/MIT dual-license notice. JLScript limits
decoded dimensions before allocating its RGBA buffer.
