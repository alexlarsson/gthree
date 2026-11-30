void sample () throws GLib.Error {
    var group = new Gthree.ResourceGroup ();
    var renderer = new Gthree.Renderer.with_resource_group (group);
    var shader = new Gthree.Shader (null, new Gthree.Uniforms (), null, null);
    shader.set_define ("COUNT", "2");
    var material = new Gthree.ShaderMaterial (shader);
    assert (material.get_shader () == shader);
    var array = new Gthree.AttributeArray (Gthree.AttributeType.FLOAT, 2, 3);
    array.set_dynamic (true);
    array.set_needs_update_range (0, 3);
    var object = new Gthree.Object ();
    object.set_before_render_callback ((obj, current_renderer, scene, camera) => {});
    var scene = new Gthree.Scene ();
    var camera = new Gthree.PerspectiveCamera (60, 1, 0.1f, 10);
    var target = new Gthree.RenderTarget (4, 4);
    uint8[] pixels = new uint8[64];
    renderer.set_render_target (target, 0, 0);
    renderer.compile (scene, camera);
    renderer.render (scene, camera);
    target.read_pixels (renderer, 0, 0, null, Gthree.MemoryFormat.R8G8B8A8, pixels, 0, false);
    renderer.set_render_target (null, 0, 0);
    renderer.reset_state ();
    renderer.unrealize ();
}
