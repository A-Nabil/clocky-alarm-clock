# Builds srmodels.bin: the wake word models for the clock's "model" partition (see partitions.csv).
# Without it the clock has no wake word, and MORE does not show the choice.
#
#   python make_wake_models.py              (Sophia, Hey Buddy and Hey Nova)
#   python make_wake_models.py sophia       (only some of them)
#
# The models are Espressif's free ESP-SR WakeNet 10 wake words. They come from the esp-sr version
# that the esp32 core 4.0.0 is built with (2.6.2), so they match its wake word engine. The first
# run downloads it (about 190 MB) next to this script; later runs use that copy.
# Then flash it to the model partition, with the clock on COM5 (change the port):
#
#   python -m esptool --chip esp32s3 -p COM5 write-flash 0xE20000 srmodels.bin
#
# The app keeps running; it finds the models after the next restart. Choose the word under MORE.
import importlib.util
import os
import shutil
import sys
import tempfile
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'srmodels.bin')
ESP_SR = '2.6.2'
URL = f'https://components-file.espressif.com/components/espressif/esp-sr/{ESP_SR}/espressif__esp-sr-v{ESP_SR}.zip'
CACHE = os.path.join(HERE, f'esp-sr-{ESP_SR}')
WORDS = {                                    # the clock's names for them (WAKE_KEYS in alarm_clock.ino): model folders
    'sophia': 'wn10_sophia',
    'heybuddy': 'wn10_en_heybuddy',
    'heynova': 'wn10_heynova',
}
PART_SIZE = 0x1E0000                         # the model partition in partitions.csv


def esp_sr():
    """The esp-sr component, downloaded once."""
    if not os.path.isdir(CACHE):
        print(f'downloading esp-sr {ESP_SR} (about 190 MB)...')
        zip_path = CACHE + '.zip'
        urllib.request.urlretrieve(URL, zip_path)
        with zipfile.ZipFile(zip_path) as z:
            z.extractall(CACHE)
        os.remove(zip_path)
    return os.path.join(CACHE, 'model')


def main():
    words = [w.lower().replace(' ', '') for w in sys.argv[1:]] or list(WORDS)
    unknown = [w for w in words if w not in WORDS]
    if unknown:
        sys.exit(f'unknown wake word {unknown}; choose from {list(WORDS)}')
    model_dir = esp_sr()
    with tempfile.TemporaryDirectory() as stage:
        for w in words:
            src, dst = os.path.join(model_dir, 'wakenet_model', WORDS[w]), os.path.join(stage, WORDS[w])
            os.makedirs(dst)
            # WakeNet 10 comes in builds per chip; the ESP32-S3 uses _p1 (as esp-sr's movemodel.py picks it)
            shutil.copy(os.path.join(src, 'wn10_data_p1'), os.path.join(dst, 'wn10_data'))
            shutil.copy(os.path.join(src, '_MODEL_INFO_p1'), os.path.join(dst, '_MODEL_INFO_'))
        spec = importlib.util.spec_from_file_location('pack_model', os.path.join(model_dir, 'pack_model.py'))
        pack = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(pack)
        pack.pack_models(stage, OUT)
    size = os.path.getsize(OUT)
    if size > PART_SIZE:
        sys.exit(f'{OUT} is {size} bytes, more than the model partition ({PART_SIZE}); choose fewer words')
    print(f'{OUT}: {", ".join(words)}, {size // 1024} KB')


if __name__ == '__main__':
    main()
