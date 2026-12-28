Import("env")
from os.path import join
p = join(env.Dir(".").srcnode().get_abspath(), "esp32s3")
DefaultEnvironment().Append(LIBPATH=[p], LIBS=["esp_audio_simple_dec", "esp_audio_codec"])
