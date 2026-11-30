void sample_area () {
    var area = new Gthree.Area (null, null);
    area.render_error.connect ((error) => { return true; });
    assert (area.get_render_error () == null);
    assert (area.get_renderer () == null);
    area.set_scene (null);
    area.set_camera (null);
}
