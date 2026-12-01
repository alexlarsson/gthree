#!/usr/bin/env python3
"""An interactive Gthree scene using only PyGObject and GTK 4.

See README.md in this directory for dependencies and build-tree invocation.
"""

import math
import sys

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Graphene", "1.0")
gi.require_version("Gthree", "1.0")
gi.require_version("GthreeGtk4", "1.0")

from gi.repository import Graphene, Gthree, GthreeGtk4, Gtk


def vec3(x, y, z):
    return Graphene.Vec3().init(x, y, z)


def colored_box():
    geometry = Gthree.Geometry.new_box(1.5, 1.5, 1.5, 1, 1, 1)
    count = geometry.get_position_count()
    colors = Gthree.Attribute.new("color", Gthree.AttributeType.FLOAT, count, 3, False)
    # The box has four separate vertices per face, so each face gets one color.
    palette = [
        vec3(1.0, 0.3, 0.2),
        vec3(0.2, 0.7, 1.0),
        vec3(0.4, 1.0, 0.6),
        vec3(1.0, 0.7, 0.2),
        vec3(0.7, 0.4, 1.0),
        vec3(0.2, 0.9, 0.9),
    ]
    for index in range(count):
        colors.set_vec3(index, palette[index // 4])
    geometry.add_attribute("color", colors)
    return geometry


class SceneWindow(Gtk.ApplicationWindow):
    def __init__(self, application):
        super().__init__(
            application=application,
            title="Gthree · Python + GTK 4",
            default_width=960,
            default_height=640,
        )
        self.angle = 0.0
        self.last_frame = None
        self.yaw, self.pitch, self.distance = 0.25, 0.3, 11.0
        self.materials = []
        self.meshes = []

        self.scene = Gthree.Scene.new()
        self.scene.set_background_color(vec3(0.025, 0.035, 0.055))
        self.camera = Gthree.PerspectiveCamera.new(45, 1, 0.1, 100)
        self.update_camera()
        self.create_scene()

        # The rendering widget lives in a separate namespace from the scene API.
        self.area = GthreeGtk4.Area.new(self.scene, self.camera)
        self.area.set_hexpand(True)
        self.area.set_vexpand(True)
        self.area.connect("resize", self.on_resize)
        self.area.connect("realize", self.on_realize)
        self.area.connect("render-error", self.on_render_error)

        header = Gtk.HeaderBar()
        self.set_titlebar(header)
        self.pause = Gtk.ToggleButton(label="Pause")
        header.pack_start(self.pause)
        wireframe = Gtk.CheckButton(label="Wireframe")
        wireframe.connect("toggled", self.on_wireframe)
        header.pack_end(wireframe)

        controls = Gtk.Box(spacing=12)
        controls.set_margin_start(18)
        controls.set_margin_end(18)
        controls.set_margin_top(12)
        controls.set_margin_bottom(12)
        controls.append(Gtk.Label(label="Roughness"))
        self.roughness = Gtk.Scale.new_with_range(
            Gtk.Orientation.HORIZONTAL, 0.05, 1, 0.01
        )
        self.roughness.set_hexpand(True)
        self.roughness.set_digits(2)
        self.roughness.set_value(0.35)
        self.roughness.connect("value-changed", self.on_roughness)
        controls.append(self.roughness)

        self.status = Gtk.Label(label="Drag to orbit · Scroll to zoom")
        self.status.set_wrap(True)
        self.status.set_margin_bottom(12)
        layout = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        layout.append(self.area)
        layout.append(controls)
        layout.append(self.status)
        self.set_child(layout)

        drag = Gtk.GestureDrag.new()
        drag.connect("drag-begin", self.on_drag_begin)
        drag.connect("drag-update", self.on_drag_update)
        self.area.add_controller(drag)
        scroll = Gtk.EventControllerScroll.new(Gtk.EventControllerScrollFlags.VERTICAL)
        scroll.connect("scroll", self.on_scroll)
        self.area.add_controller(scroll)
        self.area.add_tick_callback(self.on_tick)

    def create_scene(self):
        shapes = [
            (colored_box(), vec3(1, 1, 1)),
            (
                Gthree.Geometry.new_torus_knot(0.65, 0.22, 128, 24, 2, 3),
                vec3(0.15, 0.65, 1),
            ),
            (Gthree.Geometry.new_sphere(0.95, 48, 32), vec3(1, 0.45, 0.12)),
        ]
        for index, (geometry, color) in enumerate(shapes):
            material = Gthree.MeshStandardMaterial.new()
            material.set_color(color)
            material.set_roughness(0.35)
            material.set_metalness(0.15)
            material.set_vertex_colors(index == 0)
            mesh = Gthree.Mesh.new(geometry, material)
            mesh.set_position_xyz((index - 1) * 2.7, 0, 0)
            self.scene.add_child(mesh)
            self.materials.append(material)
            self.meshes.append(mesh)

        ground_material = Gthree.MeshStandardMaterial.new()
        ground_material.set_color(vec3(0.12, 0.15, 0.2))
        ground_material.set_roughness(0.9)
        ground = Gthree.Mesh.new(
            Gthree.Geometry.new_box(12, 0.15, 7, 1, 1, 1), ground_material
        )
        ground.set_position_xyz(0, -1.6, 0)
        self.scene.add_child(ground)

        ambient = Gthree.HemisphereLight.new(
            vec3(0.7, 0.85, 1), vec3(0.2, 0.15, 0.1), 1.5
        )
        self.scene.add_child(ambient)
        for color, intensity, position in [
            (vec3(1, 0.88, 0.75), 3.0, vec3(4, 6, 5)),
            (vec3(0.45, 0.65, 1), 2.0, vec3(-4, 2, -3)),
        ]:
            light = Gthree.DirectionalLight.new(color, intensity)
            light.set_position(position)
            self.scene.add_child(light)

    def update_camera(self):
        radius = self.distance * math.cos(self.pitch)
        self.camera.set_position_xyz(
            radius * math.sin(self.yaw),
            self.distance * math.sin(self.pitch),
            radius * math.cos(self.yaw),
        )
        self.camera.look_at_xyz(0, 0, 0)

    def on_resize(self, area, width, height):
        self.camera.set_aspect(width / max(height, 1))

    def on_realize(self, area):
        error = area.get_error()
        if error is not None:
            self.status.set_text(f"OpenGL context error: {error.message}")

    def on_render_error(self, area, error):
        self.status.set_text(f"Rendering error: {error.message}")
        return True

    def on_wireframe(self, button):
        for material in self.materials:
            material.set_is_wireframe(button.get_active())
        self.area.queue_draw()

    def on_roughness(self, scale):
        for material in self.materials:
            material.set_roughness(scale.get_value())
        self.area.queue_draw()

    def on_drag_begin(self, gesture, x, y):
        self.drag_start = self.yaw, self.pitch

    def on_drag_update(self, gesture, offset_x, offset_y):
        yaw, pitch = self.drag_start
        self.yaw = yaw - offset_x * 0.008
        self.pitch = max(-0.1, min(1.3, pitch + offset_y * 0.008))
        self.update_camera()
        self.area.queue_draw()

    def on_scroll(self, controller, dx, dy):
        self.distance = max(5, min(25, self.distance * 1.1 ** max(-10, min(10, dy))))
        self.update_camera()
        self.area.queue_draw()
        return True

    def on_tick(self, area, frame_clock):
        now = frame_clock.get_frame_time()
        if self.last_frame is not None and not self.pause.get_active():
            self.angle += min((now - self.last_frame) / 1_000_000, 0.1) * 30
            for index, mesh in enumerate(self.meshes):
                # Gthree's Euler rotation API uses degrees.
                mesh.set_rotation_xyz(self.angle * 0.4, self.angle, index * 15)
            area.queue_draw()
        self.last_frame = now
        return True


def activate(application):
    window = application.get_active_window()
    if window is None:
        window = SceneWindow(application)
    window.present()


if __name__ == "__main__":
    app = Gtk.Application(application_id="org.gnome.Gthree.PythonExample")
    app.connect("activate", activate)
    sys.exit(app.run(sys.argv))
