# RuntimeStreamedTexture2D streams through the texture_streaming module's TextureStreaming, so it
# is built only where that module is
def can_build(env, platform):
    env.module_add_dependencies("reloaded_texture_streaming", ["texture_streaming"])
    return env["rendering_device"]


def configure(env):
    pass


def get_doc_classes():
    return ["RuntimeStreamedTexture2D"]


def get_doc_path():
    return "doc_classes"
