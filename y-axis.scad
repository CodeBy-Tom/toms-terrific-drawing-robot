use <case.scad>

/* [View] */
part = "assembly"; // [assembly, front_end, screen_bridge, case_lid, rear_end, guide_cap, bearing_holder, limit_holder, y_limit_ledge, belt_clamp, belt_lid, paper_clip, plate, plate_dxf]
carriage_pos = 0.5; // [0:0.05:1]
carriage_lift = 0; // [0:5:80]
show_frame = "yes"; // [yes, no]
section = "no"; // [no, yes]

/* [Size] */
smooth_rod_length = 370; // [320:10:560]
rod_spacing = 170; // [120:5:220]

/* [Hidden] */
$fn = 32;

corner_w = 32;
corner_d = 24;
base_h = 15;
smooth_z = 52;
corner_h = smooth_z;
post_h = corner_h;
cap_h = 8;
smooth_hole = 8.6;
seat_depth = corner_d / 2;
cap_screw_x = 5.6;
cap_screw_y = 5.2;

lm8uu_od = 15;
lm8uu_len = 24;
holder_h = 18;
holder_len = 34;
holder_wid = 36;
glue_pocket = 2;
air_d = 1.5;
bearing_spread = 52;
plate_t = 6;

nema_size = 42.3;
nema_pitch = 31;
shaft_len = 22;
shaft_d = 5;
motor_plate_t = 6;
motor_gap = 3;
belt_w = 6;
belt_pitch = 2;
pulley_teeth = 20;
land_w = 7;
flange_t = 1.4;
flange_d = 17;
cheek_t = 6;
tension_travel = 8;

rod_x = rod_spacing / 2;
plate_bottom = smooth_z + lm8uu_od / 2;
shaft_z = plate_bottom - motor_gap - nema_size / 2;
pitch_r = pulley_teeth * belt_pitch / (2 * PI);
pitch_d = pitch_r * 2;
upper_belt_z = shaft_z + pitch_r;
lower_belt_z = shaft_z - pitch_r;
pulley_w = land_w + 2 * flange_t;
idler_od = 18;
idler_w = 9;
idler_track = 6.5;
idler_bore = 5;
idler_flange_t = (idler_w - idler_track) / 2;
idler_land_d = pitch_d - 1.4;
idler_air = 1.2;
land_clear = 0.40;
land_d = pitch_d - 2 * land_clear;
tooth_h = 0.62;
tooth_embed = 0.12;
back_t = 0.70;
fit = 0.30;

front_rod_y = corner_d / 2;
rear_rod_y = smooth_rod_length - corner_d / 2;
pulley_reach = 40;
idler_reach = 42;
pulley_y = rear_rod_y - pulley_reach;
idler_rod_local_y = 18;
idler_axle_y = front_rod_y + idler_reach;

sheet_w = 210;
sheet_l = 148;
paper_margin = 4;
paper_air = 1;
plate_w = sheet_w + 2 * (paper_margin + paper_air);
plate_l = sheet_l + 2 * (paper_margin + paper_air);
end_gap = 4;
carriage_y0 = corner_d + plate_l / 2 + end_gap;
carriage_y1 = smooth_rod_length - corner_d - plate_l / 2 - end_gap;
travel = carriage_y1 - carriage_y0;
carriage_y = carriage_y0 + min(1, max(0, carriage_pos)) * travel;

y_ledge_out = 20;
y_ledge_t = 2;
y_ledge_w = 18;
y_tongue_w = 11.2;
y_tongue_d = 7.6;
y_tongue_h = 8;
y_shelf_lift = 6;
y_stick_w = 8;
y_stick_h = 5;
y_holder_z = plate_bottom - holder_h;
y_shelf_z = y_holder_z - 3;
y_ledge_edge = corner_d + y_ledge_out;
y_pen_y = (carriage_y0 + carriage_y1) / 2;
y_trip = y_pen_y + 5 - sheet_l / 2;
y_stick_len = (y_trip - bearing_spread - holder_len / 2) - y_ledge_edge;

belt_x = 0;
plate_x0 = belt_x + pulley_w / 2 + 2;
motor_face = plate_x0 + motor_plate_t;

nut_end = 15;
loop_len = 2 * (pulley_y - idler_axle_y) + PI * pitch_d;
idler_half_w = 18;
pcb_slot_l = 50;
pcb_slot_d = 10;
pcb_lip = 5;
pcb_slot_x = -pcb_slot_l / 2;

cheek_gap = idler_w + 2 * idler_air;
cheek_outer = cheek_gap / 2 + cheek_t;
pinch_dx = 9;
clamp_half_x = 24;
clamp_flange_y = 26;
grip_gap = 0.35;
grip_tooth = 0.65;
belt_top_z = upper_belt_z + back_t;
belt_tip_z = upper_belt_z + tooth_embed - tooth_h;
clamp_ceil_z = (belt_top_z + grip_gap + grip_tooth) - plate_bottom;
lid_tooth_tip = belt_tip_z - grip_gap;
lid_body_top = lid_tooth_tip - grip_tooth;
lid_h = 4;
stem_bottom_z = (lid_body_top + fit) - plate_bottom;

orange = [0.95, 0.40, 0.13];
steel = [0.78, 0.80, 0.82];
zinc = [0.68, 0.70, 0.73];
birch = [0.86, 0.74, 0.52];

module vround(size, r = 2) {
    hull()
        for (x = [r, size.x - r], y = [r, size.y - r])
            translate([x, y, 0])
                cylinder(r = r, h = size.z, $fn = 20);
}

module hex_nut(af, h, hole) {
    difference() {
        rotate([0, 0, 30])
            cylinder(d = af / cos(30), h = h, $fn = 6);
        translate([0, 0, -0.4])
            cylinder(d = hole, h = h + 0.8, $fn = 20);
    }
}

module washer(od, id, t) {
    difference() {
        cylinder(d = od, h = t, $fn = 24);
        translate([0, 0, -0.4])
            cylinder(d = id, h = t + 0.8, $fn = 20);
    }
}

module stack(face, y, z, dir, af, nut_h, wod, wt, hole, axis = "x") {
    face2 = face + dir * fit;
    translate(axis == "x" ? [face2, y, z] : [y, face2, z])
        rotate(axis == "x" ? [0, 90 * dir, 0] : [-90 * dir, 0, 0])
            color(zinc) {
                washer(wod, hole, wt);
                translate([0, 0, wt])
                    hex_nut(af, nut_h, hole);
            }
}

module m8_stack_x(face, y, z, dir)
    stack(face, y, z, dir, 13, 6.5, 16, 1.6, 8.4, "x");

module rod_x(x0, x1, y, z, d) {
    translate([x0, y, z])
        rotate([0, 90, 0])
            cylinder(d = d, h = x1 - x0, $fn = 24);
}

module rod_y(y0, y1, x, z, d) {
    translate([x, y0, z])
        rotate([-90, 0, 0])
            cylinder(d = d, h = y1 - y0, $fn = 24);
}

module lm8uu() {
    color(steel)
        rotate([90, 0, 0])
            difference() {
                cylinder(d = lm8uu_od, h = lm8uu_len, center = true, $fn = 32);
                cylinder(d = 8.5, h = lm8uu_len + 2, center = true, $fn = 24);
            }
}

module gt2_pulley() {
    color([0.73, 0.75, 0.77])
        rotate([0, 90, 0])
            difference() {
                union() {
                    cylinder(d = land_d, h = land_w, center = true);
                    for (s = [-1, 1])
                        translate([0, 0, s * (land_w + flange_t) / 2])
                            cylinder(d = flange_d, h = flange_t, center = true);
                }
                cylinder(d = shaft_d + 0.4, h = pulley_w + 2, center = true);
                for (i = [0 : pulley_teeth - 1])
                    rotate([0, 0, i * 360 / pulley_teeth])
                        translate([land_d / 2 - 0.55, 0, 0])
                            cube([1.5, 1.25, land_w - 0.5], center = true);
            }
}

module idler_pulley() {
    rotate([0, 90, 0]) {
        color([0.78, 0.80, 0.83])
            difference() {
                union() {
                    cylinder(d = idler_land_d, h = idler_track, center = true, $fn = 48);
                    for (s = [-1, 1])
                        translate([0, 0, s * (idler_track + idler_flange_t) / 2])
                            cylinder(d = idler_od, h = idler_flange_t, center = true, $fn = 48);
                }
                cylinder(d = 9.2, h = idler_w + 2, center = true, $fn = 40);
            }
        color([0.55, 0.57, 0.60])
            difference() {
                cylinder(d = 9.2, h = 5, center = true, $fn = 40);
                cylinder(d = 7.4, h = 6, center = true, $fn = 32);
            }
        color(steel)
            difference() {
                cylinder(d = 7.2, h = idler_w, center = true, $fn = 32);
                cylinder(d = idler_bore, h = idler_w + 2, center = true, $fn = 24);
            }
    }
}

module nema17() {
    color([0.13, 0.13, 0.14])
        difference() {
            cube([nema_size, nema_size, nema_size], center = true);
            for (sy = [-1, 1], sz = [-1, 1])
                translate([0, sy * nema_size / 2, sz * nema_size / 2])
                    rotate([0, 90, 0])
                        cylinder(r = 3.6, h = nema_size + 2, center = true, $fn = 16);
        }
    color([0.75, 0.77, 0.79]) {
        translate([-nema_size / 2 - shaft_len, 0, 0])
            rotate([0, 90, 0])
                cylinder(d = shaft_d, h = shaft_len, $fn = 24);
        translate([-nema_size / 2 - 2, 0, 0])
            rotate([0, 90, 0])
                cylinder(d = 22, h = 2, $fn = 32);
    }
}

module y_corner() {
    color(orange)
        difference() {
            vround([corner_w, corner_d, post_h], 2.2);

            translate([corner_w / 2, seat_depth, post_h])
                rotate([-90, 0, 0])
                    cylinder(d = smooth_hole, h = seat_depth + 2, $fn = 32);

            for (x = [cap_screw_x, corner_w - cap_screw_x])
                for (y = [cap_screw_y, corner_d - cap_screw_y])
                    translate([x, y, post_h - 12.5])
                        cylinder(d = 2.4, h = 13.5, $fn = 14);
        }
}

module guide_cap() {
    color(orange)
        difference() {
            vround([corner_w, corner_d, cap_h], 2.2);
            translate([corner_w / 2, seat_depth, 0])
                rotate([-90, 0, 0])
                    cylinder(d = smooth_hole, h = seat_depth + 2, $fn = 32);
            for (x = [cap_screw_x, corner_w - cap_screw_x])
                for (y = [cap_screw_y, corner_d - cap_screw_y])
                    translate([x, y, -1])
                        cylinder(d = 3.4, h = cap_h + 2, $fn = 14);
        }
}

module motor_holder() {
    y_base = -shaft_z;
    x0 = -28;
    x1 = pulley_reach + 10;
    y1 = plate_bottom - shaft_z - 2;
    ear_h = base_h;

    color(orange)
        difference() {
            union() {
                hull()
                    for (x = [x0 + 4, x1 - 4], y = [y_base + 4, y1 - 4])
                        translate([x, y, 0])
                            cylinder(r = 4, h = motor_plate_t, $fn = 20);
                translate([pulley_reach - 8, y_base, 4])
                    cube([16, ear_h, 24]);
                translate([-nema_size / 2 - 1, y_base, 0])
                    cube([
                        nema_size + 2,
                        shaft_z - nema_size / 2 - 0.4,
                        motor_plate_t + nema_size + fit
                    ]);
            }

            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * nema_pitch / 2, sy * nema_pitch / 2, -1])
                    cylinder(d = 3.4, h = motor_plate_t + 2, $fn = 16);
            translate([0, 0, -1])
                cylinder(d = 12, h = motor_plate_t + 2, $fn = 32);
            translate([0, 0, motor_plate_t - 3])
                cylinder(d = 23, h = 5, $fn = 32);
        }
}

module y_idler() {
    axle_z = shaft_z;
    cheek_top = axle_z + idler_od / 2 + 3;
    foot_h = base_h;
    foot_y0 = front_rod_y - idler_axle_y - 8;
    cheek_y0 = -14;
    cheek_y1 = 16;
    boss_d = 6.4;

    color(orange)
        difference() {
            union() {
                translate([-idler_half_w, foot_y0, 0])
                    vround([idler_half_w * 2, cheek_y0 - foot_y0, foot_h], 2);
                for (s = [-1, 1])
                    translate([s * cheek_gap / 2 - (s < 0 ? cheek_t : 0), cheek_y0, 0])
                        cube([cheek_t, cheek_y1 - cheek_y0, cheek_top]);
                translate([-cheek_outer, cheek_y0, 0])
                    cube([cheek_outer * 2, cheek_y1 - cheek_y0, foot_h]);
                for (s = [-1, 1])
                    translate([s * cheek_gap / 2, 0, axle_z])
                        rotate([0, s > 0 ? -90 : 90, 0])
                            cylinder(d = boss_d, h = idler_air - fit, $fn = 24);
            }

            translate([0, 0, axle_z])
                rotate([0, 90, 0])
                    cylinder(d = 5.5, h = cheek_outer * 2 + 8, center = true, $fn = 20);
        }
}

module bearing_holder(shover = false) {
    cz = holder_h - lm8uu_od / 2;
    seat_len = lm8uu_len + 0.6;
    seat_d = lm8uu_od + 1.0;
    color(orange)
        union() {
            difference() {
                translate([-holder_wid / 2, -holder_len / 2, 0])
                    vround([holder_wid, holder_len, holder_h + glue_pocket], 2);

                translate([0, -holder_len, cz])
                    rotate([-90, 0, 0])
                        cylinder(d = 10, h = holder_len * 2, $fn = 28);
                translate([0, -seat_len / 2, cz])
                    rotate([-90, 0, 0])
                        cylinder(d = seat_d, h = seat_len, $fn = 36);
                translate([-seat_d / 2, -seat_len / 2, cz])
                    cube([seat_d, seat_len, holder_h + glue_pocket]);
            }
            if (shover)
                translate([-y_stick_w / 2, -holder_len / 2 - y_stick_len, 0])
                    cube([y_stick_w, y_stick_len + 0.2, y_stick_h]);
        }
}

module belt_clamp() {
    pad_t = 6;
    half_x = clamp_half_x;
    half_y = clamp_flange_y / 2 + 2;
    stem_x = 13;
    pad_top = -fit;

    color(orange)
        union() {
            difference() {
                union() {
                    translate([-half_x, -(half_y - 2), -pad_t])
                        vround([half_x * 2, (half_y - 2) * 2, pad_t + pad_top], 2);
                    translate([-stem_x, -half_y, stem_bottom_z])
                        cube([stem_x * 2, half_y * 2, pad_top - stem_bottom_z]);
                    translate([-half_x, -(half_y - 2), pad_top])
                        vround([half_x * 2, (half_y - 2) * 2, glue_pocket + fit], 2);
                }
                translate([-belt_w / 2 - 0.7, -half_y - 1, stem_bottom_z - 1])
                    cube([belt_w + 1.4, half_y * 2 + 2, clamp_ceil_z - (stem_bottom_z - 1)]);
                for (sx = [-1, 1]) {
                    translate([sx * pinch_dx, 0, stem_bottom_z - 0.2])
                        rotate([0, 0, 30])
                            cylinder(d = 6.6 / cos(30), h = 2.8, $fn = 6);
                    translate([sx * pinch_dx, 0, stem_bottom_z + 2.4])
                        cylinder(d = 3.3, h = 8, $fn = 14);
                }
            }
            for (i = [-5 : 5])
                translate([-belt_w / 2 + 0.4, i * 2 - 0.28, clamp_ceil_z - grip_tooth])
                    cube([belt_w - 0.8, 0.56, grip_tooth + 0.8]);
        }
}

module belt_lid() {
    color(orange)
        union() {
            difference() {
                translate([-12, -15, 0])
                    vround([24, 30, lid_h], 1.6);
                for (sx = [-1, 1])
                    translate([sx * pinch_dx, 0, -1])
                        cylinder(d = 3.4, h = lid_h + 2, $fn = 14);
            }
            for (i = [-5 : 5])
                translate([-belt_w / 2 + 0.2, i * 2 - 0.5, lid_h - 0.3])
                    cube([belt_w - 0.4, 1.0, 1.45]);
        }
}

module at_each_bearing() {
    for (p = [
        [-rod_x, 0],
        [ rod_x, -bearing_spread],
        [ rod_x,  bearing_spread]
    ])
        translate([p[0], p[1], 0])
            children();
}

stop_t = 2.2;
stop_h = 1.8;
stop_leg = 12;

module paper_stops() {
    color([0.62, 0.48, 0.30])
        for (sx = [-1, 1], sy = [-1, 1]) {
            ix = sx * (plate_w / 2 - paper_margin);
            iy = sy * (plate_l / 2 - paper_margin);
            translate([
                sx > 0 ? ix - stop_leg : ix,
                sy > 0 ? iy : iy - stop_t,
                plate_t
            ])
                cube([stop_leg, stop_t, stop_h]);
            translate([
                sx > 0 ? ix : ix - stop_t,
                sy > 0 ? iy - stop_leg : iy,
                plate_t
            ])
                cube([stop_t, stop_leg, stop_h]);
        }
}

clip_leg = 14;
clip_t = 2;

module paper_clip_shape() {
    linear_extrude(clip_t)
        polygon([[0, 0], [-clip_leg, 0], [0, -clip_leg]]);
}

module paper_clips() {
    for (sx = [-1, 1], sy = [-1, 1]) {
        ix = plate_w / 2 - paper_margin;
        iy = plate_l / 2 - paper_margin;
        translate([
            sx * (ix + stop_t),
            sy * (iy + stop_t),
            plate_t + stop_h
        ])
            scale([sx, sy, 1])
                paper_clip_shape();
    }
}

module y_limit_ledge() {
    color(orange) {
        translate([-y_ledge_w / 2, 0, y_shelf_lift])
            cube([y_ledge_w, y_ledge_out, y_ledge_t]);
        translate([-y_tongue_w / 2, -y_tongue_d, 0])
            cube([y_tongue_w, y_tongue_d, y_tongue_h]);
    }
}

module drawing_plate() {
    color(birch)
        difference() {
            translate([-plate_w / 2, -plate_l / 2, 0])
                vround([plate_w, plate_l, plate_t], 3);

            at_each_bearing() {
                translate([
                    -holder_wid / 2 - 0.4,
                    -holder_len / 2 - 0.4,
                    -0.2
                ])
                    vround([holder_wid + 0.8, holder_len + 0.8, glue_pocket + 0.2], 2.3);
                for (sx = [-1, 1], sy = [-1, 1])
                    translate([sx * 12, sy * 8, -1])
                        cylinder(d = air_d, h = plate_t + 2, $fn = 12);
            }

            translate([
                -clamp_half_x - 0.4,
                -clamp_flange_y / 2 - 0.4,
                -0.2
            ])
                vround([clamp_half_x * 2 + 0.8, clamp_flange_y + 0.8, glue_pocket + 0.2], 2.3);
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 16, sy * 6, -1])
                    cylinder(d = air_d, h = plate_t + 2, $fn = 12);
        }
    paper_stops();
}

module frame_rods() {
    color(steel)
        for (sx = [-1, 1])
            rod_y(seat_depth + fit, smooth_rod_length - seat_depth - fit, sx * rod_x, smooth_z, 8);
}

module end_bar(y0) {
    inner = rod_x - corner_w / 2;
    into = 6;
    color(orange)
        translate([-inner - into, y0, 0])
            cube([2 * inner + 2 * into, corner_d, base_h]);
}

module end_posts(y0) {
    difference() {
        union() {
            for (sx = [-1, 1])
                translate([sx * rod_x - corner_w / 2, y0, 0])
                    face_inward(y0)
                        y_corner();
        }
        for (sx = [-1, 1], z = y_post_screw_z())
            translate([sx * (y_post_outer() + 1), y0 + corner_d / 2, z])
                rotate([0, -sx * 90, 0])
                    cylinder(d = 2.4, h = 14, $fn = 14);
        if (y0 < 1)
            translate([
                rod_x - y_tongue_w / 2 - 0.4,
                corner_d - y_tongue_d - 0.6,
                y_shelf_z - y_shelf_lift - 0.4
            ])
                cube([y_tongue_w + 0.8, y_tongue_d + 1.6, y_tongue_h + 0.8]);
    }
}

case_overlap = 2.5;

module controller_transform() {
    span = controller_span();
    cx = (span[0] + span[1]) / 2;
    cy = (span[2] + span[3]) / 2;
    face = cy - span[2];
    translate([0, case_overlap - face, 0])
        rotate([0, 0, 180])
            translate([-cx, -cy, 0])
                children();
}

dupont_len = 14;
tft_gap = 1.5 * dupont_len;
tft_pcb_x = 55.04;
tft_pcb_y = 89.30;
tft_hole_x = 49.04;
tft_hole_y = 83.30;
tft_plate_t = 3;
tft_clear = 1.6;
tft_wall = 3;
tft_stack = 4.5;
tft_rim = 2.5;
tft_air = 2;
tft_bite = 2.5;
tft_out = 3;
tft_post_d = 8;
tft_pilot_d = 2.4;
tft_pilot_h = 8;
tft_slot_w = 36;
tft_hex_af = 4.8;
tft_hex_web = 1.2;
tft_hex_dx = tft_hex_af + tft_hex_web;
tft_hex_dy = tft_hex_dx * sqrt(3) / 2;
tft_hex_r = tft_hex_af / sqrt(3);
tft_aa = [48.6, 64.8];
tft_bezel_t = 5.4;
tft_bezel_play = 0.3;
tft_pcb_edge = 1.6;
tft_screw_d = 3.4;
tft_head_d = 6.2;
tft_head_h = 2.2;
tft_lead_gap = 4.5;

function tft_y_face() = case_overlap - (controller_span()[3] - controller_span()[2]);

function tft_world(p) =
    let (
        span = controller_span(),
        cx = (span[0] + span[1]) / 2,
        cy = (span[2] + span[3]) / 2,
        face = cy - span[2]
    )
    [cx - p[0], cy - p[1] + case_overlap - face];

module tft_place() {
    outer = controller_outer();
    a = tft_world(outer[0]);
    b = tft_world(outer[3]);
    tu = (b - a) / norm(b - a);
    n = [-tu[1], tu[0]];
    along = tft_pcb_x / 2 + tft_clear + tft_wall;
    s_post = (0 - a[1]) / tu[1];
    c = a + tu * (s_post + 1 + along);
    yf = tft_y_face();
    translate([n[0] * tft_out, n[1] * tft_out, 0])
        multmatrix([
            [tu[0], -n[0], 0, yf * n[0] + c[0]],
            [tu[1], -n[1], 0, yf * n[1] + c[1]],
            [0, 0, 1, 0],
            [0, 0, 0, 1]
        ])
            children();
}

module tft_front_close() {
    fr = tft_world(controller_outer()[3]);
    x_in = tft_pcb_x / 2 + tft_clear;
    y_face = tft_y_face();
    top = tft_plate_t + tft_gap + tft_stack + tft_rim;
    color(orange)
        hull() {
            translate([fr[0] - 6, fr[1] - 0.2, 0])
                cube([6.6, 2.4, top]);
            tft_place()
                translate([x_in, y_face, 0])
                    cube([tft_wall, tft_bite, top]);
        }
}

module tft_shell() {
    y_face = tft_y_face();
    y_pcb_back = y_face - tft_air;
    y_pcb_front = y_pcb_back - tft_pcb_y;
    x_in = tft_pcb_x / 2 + tft_clear;
    x_out = x_in + tft_wall;
    y_in = y_pcb_front - tft_clear;
    y_out = y_in - tft_wall;
    y_back = y_face + tft_bite + tft_out;
    top = tft_plate_t + tft_gap + tft_stack + tft_rim;
    cy = y_pcb_back - tft_pcb_y / 2;
    hx = tft_hole_x / 2;
    hy = tft_hole_y / 2;
    color(orange)
        difference() {
            union() {
                difference() {
                    union() {
                        translate([-x_out, y_out, 0])
                            cube([2 * x_out, y_back - y_out, tft_plate_t]);
                        translate([-x_out, y_out, 0])
                            cube([tft_wall, y_back - y_out, top]);
                        translate([x_in, y_out, 0])
                            cube([tft_wall, y_back - y_out, top]);
                        translate([-x_out, y_out, 0])
                            cube([2 * x_out, y_in - y_out, top]);
                        translate([-x_out, y_face, 0])
                            cube([2 * x_out, tft_bite + tft_out, top]);
                    }
                    translate([-x_in, y_in, tft_plate_t])
                        cube([2 * x_in, y_face - y_in + 0.02, top]);
                }
                for (sx = [-1, 1], sy = [-1, 1])
                    translate([sx * hx, cy + sy * hy, tft_plate_t - 0.02])
                        cylinder(d = tft_post_d, h = tft_gap + 0.02, $fn = 24);
            }
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * hx, cy + sy * hy, tft_plate_t + tft_gap - tft_pilot_h])
                    cylinder(d = tft_pilot_d, h = tft_pilot_h + 0.4, $fn = 16);
            tft_floor_grid(x_in, y_in, y_face, cy, hx, hy);
        }
}

module tft_floor_grid(x_in, y_in, y_face, cy, hx, hy) {
    edge = tft_hex_r + 1.6;
    x0 = -(x_in - edge);
    x1 = x_in - edge;
    y0 = y_in + edge;
    y1 = y_face - edge;
    cols = floor((x1 - x0) / tft_hex_dx);
    rows = floor((y1 - y0) / tft_hex_dy);
    ox = (x0 + x1) / 2 - (cols - 1) * tft_hex_dx / 2;
    oy = (y0 + y1) / 2 - (rows - 1) * tft_hex_dy / 2;
    keep = tft_post_d / 2 + tft_hex_r + 0.8;
    for (c = [0:cols - 1], r = [0:rows - 1])
        if (min([
            for (sx = [-1, 1], sy = [-1, 1])
                norm([
                    ox + c * tft_hex_dx + (r % 2) * tft_hex_dx / 2 - sx * hx,
                    oy + r * tft_hex_dy - (cy + sy * hy)
                ])
        ]) > keep)
            translate([
                ox + c * tft_hex_dx + (r % 2) * tft_hex_dx / 2,
                oy + r * tft_hex_dy,
                -0.2
            ])
                linear_extrude(tft_plate_t + 0.4)
                    rotate(30)
                        circle(r = tft_hex_r, $fn = 6);
}

module tft_bridge_shape() {
    y_face = tft_y_face();
    y_pcb_back = y_face - tft_air;
    y_pcb_front = y_pcb_back - tft_pcb_y;
    x_in = tft_pcb_x / 2 + tft_clear;
    y_in = y_pcb_front - tft_clear;
    cy = y_pcb_back - tft_pcb_y / 2;
    z0 = tft_plate_t + tft_gap + tft_pcb_edge;
    hx = tft_hole_x / 2;
    hy = tft_hole_y / 2;
    outer_x = 2 * (x_in - tft_bezel_play);
    outer_y = (y_face - y_in) - 2 * tft_bezel_play;
    mid_y = (y_face + y_in) / 2;
    win_x = tft_aa[0] + 0.6;
    win_y = tft_aa[1] + 0.6;
    wy = cy - mid_y;
    pad = tft_head_d + 2;
    color(orange)
        translate([0, mid_y, z0])
            difference() {
                union() {
                    translate([0, 0, tft_lead_gap])
                        linear_extrude(tft_bezel_t - tft_lead_gap)
                            square([outer_x, outer_y], center = true);
                    for (sx = [-1, 1], sy = [-1, 1])
                        translate([
                            sx * hx - pad / 2,
                            sy > 0
                                ? wy + hy - pad / 2 + 1.45
                                : wy - hy - pad / 2,
                            0
                        ])
                            cube([pad, pad - 1.45, tft_bezel_t]);
                }
                translate([0, wy, -0.2])
                    linear_extrude(tft_bezel_t + 0.4)
                        square([win_x, win_y], center = true);
                for (sx = [-1, 1], sy = [-1, 1]) {
                    translate([sx * hx, wy + sy * hy, tft_bezel_t - tft_head_h])
                        cylinder(d = tft_head_d, h = tft_head_h + 0.3, $fn = 32);
                    translate([sx * hx, wy + sy * hy, -0.2])
                        cylinder(d = tft_screw_d, h = tft_bezel_t + 0.4, $fn = 24);
                }
            }
}

module tft_bridge() {
    tft_place()
        tft_bridge_shape();
}

module tft_bridge_print() {
    z0 = tft_plate_t + tft_gap + tft_pcb_edge;
    translate([0, 0, -z0])
        tft_bridge_shape();
}

module tft_wire_slot() {
    y_face = tft_y_face();
    translate([-tft_slot_w / 2, y_face - 4 - tft_out, tft_plate_t + 3])
        cube([tft_slot_w, 9 + tft_out, tft_gap - 7]);
}

module controller_joint() {
    span = controller_span();
    half = (span[1] - span[0]) / 2 + 4;
    color(orange)
        translate([-half, -0.4, 0])
            cube([2 * half, pcb_slot_d + 4.4, base_h]);
}

module front_end() {
    difference() {
        union() {
            difference() {
                union() {
                    end_posts(0);
                    end_bar(0);
                    translate([belt_x, idler_axle_y, 0])
                        y_idler();
                }
                translate([pcb_slot_x, -1, pcb_lip])
                    cube([pcb_slot_l, pcb_slot_d + 1, base_h - 2 * pcb_lip]);
            }
            controller_transform()
                color(orange)
                    base();
            controller_joint();
            tft_place()
                tft_shell();
            tft_front_close();
        }
        tft_place()
            tft_wire_slot();
    }
}

module rear_end() {
    y0 = smooth_rod_length - corner_d;
    union() {
        end_posts(y0);
        end_bar(y0);
        translate([plate_x0, pulley_y, shaft_z])
            rotate([0, 90, 0])
                rotate([0, 0, 90])
                    motor_holder();
    }
}

module face_inward(y0) {
    if (y0 > corner_d)
        translate([corner_w / 2, corner_d / 2, 0])
            rotate([0, 0, 180])
                translate([-corner_w / 2, -corner_d / 2, 0])
                    children();
    else
        children();
}

module guide_caps() {
    head = 3;
    for (sx = [-1, 1], y0 = [0, smooth_rod_length - corner_d])
        translate([sx * rod_x - corner_w / 2, y0, corner_h - 0.05])
            face_inward(y0) {
                guide_cap();
                for (x = [cap_screw_x, corner_w - cap_screw_x])
                    for (y = [cap_screw_y, corner_d - cap_screw_y])
                        color(steel) {
                            translate([x, y, cap_h])
                                cylinder(d = 5.5, h = head, $fn = 6);
                            translate([x, y, cap_h - 16])
                                cylinder(d = 3, h = 16, $fn = 12);
                        }
            }
}

module gt2_tooth() {
    hull() {
        translate([-belt_w / 2 + 0.35, -0.36, 0])
            cube([belt_w - 0.7, 0.72, 0.08]);
        translate([-belt_w / 2 + 0.35, -0.14, tooth_h - 0.08])
            cube([belt_w - 0.7, 0.28, 0.08]);
    }
}

module belt() {
    y_id = idler_axle_y;
    y_pu = pulley_y;
    end_clear = 5;

    module backing(y0, y1, z0) {
        if (y1 > y0 + 0.4)
            translate([belt_x - belt_w / 2, y0, z0])
                cube([belt_w, y1 - y0, back_t]);
    }

    module teeth_run(y0, y1, z_root, dir) {
        if (y1 > y0 + 2)
            for (i = [floor(y0 / belt_pitch) : ceil(y1 / belt_pitch)]) {
                y = i * belt_pitch + belt_pitch / 2;
                if (y > y0 + 0.8 && y < y1 - 0.8)
                    translate([belt_x, y, z_root])
                        rotate([dir > 0 ? 0 : 180, 0, 0])
                            gt2_tooth();
            }
    }

    module arc(y_axle, sgn) {
        steps = 18;
        r = pitch_r + 0.48;
        bs = 0.62;
        for (i = [0 : steps - 1]) {
            a0 = i * 180 / steps;
            a1 = (i + 1) * 180 / steps;
            hull() {
                translate([belt_x, y_axle + sgn * r * sin(a0), shaft_z + r * cos(a0)])
                    cube([belt_w, bs, bs], center = true);
                translate([belt_x, y_axle + sgn * r * sin(a1), shaft_z + r * cos(a1)])
                    cube([belt_w, bs, bs], center = true);
            }
        }
        dang = belt_pitch / pitch_r * (180 / PI);
        r_base = pitch_r + tooth_embed;
        for (a = [16 : dang : 164]) {
            theta = sgn > 0 ? 180 - a : 180 + a;
            translate([belt_x,
                       y_axle + sgn * sin(a) * r_base,
                       shaft_z + cos(a) * r_base])
                rotate([theta, 0, 0])
                    gt2_tooth();
        }
    }

    color([0.10, 0.10, 0.11]) {
        backing(y_id, y_pu, upper_belt_z);
        teeth_run(y_id + end_clear, y_pu - end_clear, upper_belt_z + tooth_embed, -1);
        backing(y_id, y_pu, lower_belt_z - back_t);
        teeth_run(y_id + end_clear, y_pu - end_clear, lower_belt_z - tooth_embed, 1);
        arc(y_id, -1);
        arc(y_pu, 1);
    }
}

module carriage() {
    translate([0, carriage_y, plate_bottom + fit + carriage_lift])
        drawing_plate();
    translate([0, carriage_y, plate_bottom + fit + carriage_lift])
        paper_clips();

    translate([0, carriage_y, carriage_lift]) {
        translate([-rod_x, 0, plate_bottom - holder_h])
            bearing_holder();
        translate([-rod_x, 0, smooth_z])
            lm8uu();
        for (dy = [-bearing_spread, bearing_spread]) {
            translate([rod_x, dy, plate_bottom - holder_h])
                bearing_holder(dy < 0);
            translate([rod_x, dy, smooth_z])
                lm8uu();
        }
    }

    translate([belt_x, carriage_y, plate_bottom + carriage_lift])
        belt_clamp();

    translate([belt_x, carriage_y, lid_body_top - lid_h + carriage_lift])
        belt_lid();

    if (carriage_lift < 1) {
        color([0.98, 0.98, 0.96]) {
            translate([
                -sheet_w / 2,
                carriage_y - sheet_l / 2,
                plate_bottom + fit + plate_t + carriage_lift
            ])
                cube([sheet_w, sheet_l, 0.25]);
        }
    }
}

module drivetrain() {
    if (show_frame != "yes") {
        translate([plate_x0, pulley_y, shaft_z])
            rotate([0, 90, 0])
                rotate([0, 0, 90])
                    motor_holder();
        translate([belt_x, idler_axle_y, 0])
            y_idler();
    }

    translate([motor_face + fit + nema_size / 2, pulley_y, shaft_z])
        nema17();

    translate([belt_x, pulley_y, shaft_z])
        gt2_pulley();

    translate([belt_x, idler_axle_y, shaft_z])
        idler_pulley();

    head_h = 3.2;
    nut_th = 4.6;
    axle_x0 = belt_x - cheek_outer - fit - head_h;
    nut_x = belt_x + cheek_outer + fit;
    color(steel)
        translate([axle_x0, idler_axle_y, shaft_z])
            rotate([0, 90, 0])
                cylinder(d = 8.5, h = head_h, $fn = 6);
    color(steel)
        translate([axle_x0, idler_axle_y, shaft_z])
            rotate([0, 90, 0])
                cylinder(d = 5, h = (nut_x + nut_th + 1.2) - axle_x0, $fn = 16);
    color(zinc)
        translate([nut_x, idler_axle_y, shaft_z])
            rotate([0, 90, 0])
                hex_nut(8, nut_th, 5.5);
}

module controller_mount() {
    controller_transform() {
        translate([0, 0, controller_lid_z()])
            color(orange)
                lid();
        board_model();
    }
}

module assembly() {
    if (show_frame == "yes") {
        frame_rods();
        front_end();
        tft_bridge();
        translate([rod_x, corner_d, y_shelf_z - y_shelf_lift])
            y_limit_ledge();
        rear_end();
        guide_caps();
    } else
        controller_transform()
            color(orange)
                base();
    controller_mount();
    drivetrain();
    carriage();

    if (carriage_lift < 1)
        belt();
}

module assembly_view() {
    if (section == "yes")
        difference() {
            assembly();
            translate([8, -50, -20])
                cube([360, smooth_rod_length + 100, 160]);
        }
    else
        assembly();
}

module belt_clamp_print() {
    rotate([0, 180, 0])
        belt_clamp();
}

function y_plate_size() = [plate_w, plate_l];
function y_sheet_size() = [sheet_w, sheet_l];
function y_travel() = [carriage_y0, carriage_y1];
function y_paper_z() = plate_bottom + fit + plate_t + 0.25;
function y_plate_bottom() = plate_bottom;
function y_post_outer() = rod_x + corner_w / 2;
function y_post_y() = [corner_d / 2, smooth_rod_length - corner_d / 2];
function y_post_screw_z() = [14, 24];
module y_machine() { assembly_view(); }

if (part == "assembly")
    assembly_view();
else if (part == "front_end")
    front_end();
else if (part == "screen_bridge")
    tft_bridge_print();
else if (part == "case_lid")
    color(orange)
        lid();
else if (part == "rear_end")
    translate([0, -(smooth_rod_length - corner_d), 0])
        rear_end();
else if (part == "guide_cap")
    rotate([180, 0, 0])
        guide_cap();
else if (part == "bearing_holder")
    bearing_holder();
else if (part == "limit_holder")
    bearing_holder(true);
else if (part == "y_limit_ledge")
    y_limit_ledge();
else if (part == "belt_clamp")
    belt_clamp_print();
else if (part == "belt_lid")
    belt_lid();
else if (part == "paper_clip")
    color(orange)
        paper_clip_shape();
else if (part == "plate")
    drawing_plate();
else if (part == "plate_dxf")
    projection(cut = true)
        translate([0, 0, -plate_t / 2])
            drawing_plate();
