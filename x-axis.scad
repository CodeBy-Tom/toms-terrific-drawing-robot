use <y-axis.scad>
use <pen-lift.scad>

/* [View] */
part = "assembly"; // [assembly, left_tower, right_tower, carriage, belt_lid, bearing_plate, limit_ledge, braces]
x_pos = 0.5; // [0:0.05:1]

/* [Hidden] */
$fn = 24;

orange = [0.95, 0.40, 0.13];
steel = [0.78, 0.80, 0.82];
zinc = [0.68, 0.70, 0.73];
black = [0.14, 0.14, 0.15];

plate = y_plate_size();
sheet = y_sheet_size();
travel_y = y_travel();
paper_z = y_paper_z();
tip = pen_tip();
msc = pen_mount_screws();
boss = pen_boss();

y_pen = (travel_y[0] + travel_y[1]) / 2;
x_pen = -sheet[0] / 2 + min(1, max(0, x_pos)) * sheet[0];
pen_o = [x_pen - tip[0], y_pen - tip[1], paper_z];

rod_y = pen_o[1] + 3.9 - 22.6 - 16;
rod_z = [paper_z + 22, paper_z + 58];
rod_hole = 8.6;
rod_mid_z = (rod_z[0] + rod_z[1]) / 2;
ledge_out = 20;
ledge_t = 2;

tower_xi = 164;
tower_xo = 180;
tower_y0 = rod_y - 16;
tower_y1 = rod_y + 16;
limit_x = sheet[0] / 2 + 8;
finger_over = 16;
finger_x = (tower_xi - ledge_out + finger_over) - limit_x;

screw_y = pen_o[1] + msc[0];
screw_z = [pen_o[2] + msc[1], pen_o[2] + msc[2]];
boss_x0 = pen_o[0] + boss[0];
boss_y0 = pen_o[1] + boss[2];
boss_y1 = pen_o[1] + boss[3];
ear_t = 6;
ear_x0 = boss_x0 - ear_t;

pulley_x = 146;
pulley_y = rod_y - 28;
pitch_r = 20 * 2 / (2 * PI);
upper_z = rod_z[0] + pitch_r;
lower_z = rod_z[0] - pitch_r;
loop_len = 2 * (pulley_x * 2) + 2 * PI * pitch_r;

nema = 42.3;
nema_pitch = 31;
plate_t = 6;
face_y = pulley_y - 16;
shelf_z0 = rod_z[0] - 36;
shelf_z1 = rod_z[0] - 22;

cheek_t = 6;
cheek_gap = 9 + 2.4;
cheek_outer = cheek_gap / 2 + cheek_t;

belt_w = 6;
belt_pitch = 2;
back_t = 0.70;
tooth_h = 0.62;
tooth_embed = 0.12;
grip_gap = 0.35;
grip_tooth = 0.65;

plate_screw_dy = 10.5;
plate_margin = 6;
plate_half_x = 15.6;
plate_half_y = plate_screw_dy + plate_margin;
plate_fit = 0.4;
win_half_x = plate_half_x + plate_fit;
win_half_y = plate_half_y + plate_fit;
cradle_rim = 3.2;
cradle_half_y = win_half_y + cradle_rim;

module drive_shelf(x0, x1) {
    translate([min(x0, x1), face_y, shelf_z0])
        cube([abs(x1 - x0), tower_y0 + 4 - face_y, shelf_z1 - shelf_z0]);
}

module motor_mount() {
    drive_shelf(-pulley_x - 30, -pulley_x + 28);
    translate([-pulley_x - 26, face_y, rod_z[0] - 26])
        cube([52, plate_t, 52]);
    motor_bottom = rod_z[0] - nema / 2;
    translate([-pulley_x - nema / 2 - 1, face_y - nema - 1, motor_bottom - 8.4])
        cube([nema + 2, nema + 5, 8]);
}

module idler_mount() {
    drive_shelf(pulley_x - 18, pulley_x + 34);
    for (s = [-1, 1]) {
        y0 = pulley_y + s * cheek_gap / 2 - (s < 0 ? cheek_t : 0);
        translate([pulley_x, y0, rod_z[0]])
            rotate([-90, 0, 0])
                cylinder(d = 26, h = cheek_t, $fn = 28);
        translate([pulley_x - 5, y0, shelf_z0])
            cube([10, cheek_t, rod_z[0] - shelf_z0]);
    }
    translate([pulley_x, pulley_y - cheek_gap / 2, rod_z[0]])
        rotate([-90, 0, 0])
            cylinder(d = 6.4, h = 1.0, $fn = 20);
    translate([pulley_x, pulley_y + cheek_gap / 2, rod_z[0]])
        rotate([90, 0, 0])
            cylinder(d = 6.4, h = 1.0, $fn = 20);
}

module x_tower(right = true) {
    s = right ? 1 : -1;
    x0 = min(s * tower_xi, s * tower_xo);
    x1 = max(s * tower_xi, s * tower_xo);
    foot0 = min(s * tower_xi, s * (tower_xo + 16));
    foot1 = max(s * tower_xi, s * (tower_xo + 16));
    color(orange)
        difference() {
            union() {
                translate([foot0, rod_y - 28, 0])
                    cube([foot1 - foot0, 56, 8]);
                translate([x0, tower_y0, 8])
                    cube([x1 - x0, tower_y1 - tower_y0, rod_z[1] + 16 - 8]);
                translate([x0, tower_y0 - 14, 6])
                    cube([x1 - x0, 14, 36]);
                translate([x0, tower_y1, 6])
                    cube([x1 - x0, 14, 36]);
                if (right)
                    idler_mount();
                else
                    motor_mount();
            }
            for (z = rod_z)
                translate([x0 - 1, rod_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = rod_hole, h = x1 - x0 + 2, $fn = 24);
            if (!right)
                translate([s * tower_xi - 8, rod_y - 6, rod_mid_z - 7])
                    cube([8.2, 12, 14]);
            for (z = y_post_screw_z()) {
                translate([s * (tower_xi + 8), tower_y0 - 15, z])
                    rotate([-90, 0, 0])
                        cylinder(d = 2.4, h = 16, $fn = 12);
                translate([s * (tower_xi + 8), tower_y1 + 15, z])
                    rotate([90, 0, 0])
                        cylinder(d = 2.4, h = 16, $fn = 12);
            }
            if (right) {
                translate([pulley_x, pulley_y - 20, rod_z[0]])
                    rotate([-90, 0, 0])
                        cylinder(d = 5.5, h = 40, $fn = 18);
            } else {
                translate([-pulley_x, face_y - 1, rod_z[0]])
                    rotate([-90, 0, 0])
                        cylinder(d = 12, h = plate_t + 2, $fn = 24);
                translate([-pulley_x, face_y - 0.2, rod_z[0]])
                    rotate([-90, 0, 0])
                        cylinder(d = 23, h = 3.2, $fn = 28);
                for (sx = [-1, 1], sz = [-1, 1])
                    translate([-pulley_x + sx * nema_pitch / 2, face_y - 1, rod_z[0] + sz * nema_pitch / 2])
                        rotate([-90, 0, 0])
                            cylinder(d = 3.4, h = plate_t + 2, $fn = 14);
            }
        }
}

module x_rods() {
    color(steel)
        for (z = rod_z)
            rod_x(-tower_xo + 0.4, tower_xo - 0.4, rod_y, z, 8);
}

clamp_x0 = x_pen - 12;
clamp_x1 = x_pen + 12;
belt_back_top = upper_z + back_t;
belt_tip_z = upper_z + tooth_embed - tooth_h;
ceil_tip_z = belt_back_top + grip_gap;
lid_tip_z = belt_tip_z - grip_gap;
lid_h = 4;

module x_bearing_plate(z, screws = true) {
    s = z > rod_z[0] + 1 ? 1 : -1;
    color(orange)
        difference() {
            translate([x_pen - plate_half_x, rod_y - plate_half_y, s > 0 ? z + 7.7 : z - 11.1])
                cube([plate_half_x * 2, plate_half_y * 2, 3.4]);
            for (sy = [-1, 1]) {
                translate([x_pen, rod_y + sy * plate_screw_dy, z + s * 7.4 - (s > 0 ? 0 : 4)])
                    cylinder(d = 3.4, h = 5, $fn = 12);
                translate([x_pen, rod_y + sy * plate_screw_dy, s > 0 ? z + 8.6 : z - 11.3])
                    cylinder(d = 6.2, h = 2.8, $fn = 16);
            }
        }
    if (screws)
        for (sy = [-1, 1])
            color(steel) {
                translate([x_pen, rod_y + sy * plate_screw_dy, s > 0 ? z + 8.7 : z - 10.9])
                    cylinder(d = 5.5, h = 2.2, $fn = 6);
                translate([x_pen, rod_y + sy * plate_screw_dy, s > 0 ? z - 0.4 : z - 8.7])
                    cylinder(d = 3, h = 9.1, $fn = 12);
            }
}

module x_carriage(hardware = true) {
    color(orange)
        difference() {
            union() {
                translate([x_pen - 18, rod_y - cradle_half_y, rod_z[1] - 10])
                    cube([36, cradle_half_y * 2, 21.2]);
                translate([x_pen - 18, rod_y - cradle_half_y, rod_z[0] - 11.2])
                    cube([36, cradle_half_y * 2, 21.2]);
                translate([x_pen - 14, rod_y - (cradle_half_y - 4), rod_z[0] + 9.6])
                    cube([28, (cradle_half_y - 4) * 2, rod_z[1] - rod_z[0] - 19.2]);
                for (sx = [-1, 1])
                    translate([x_pen + (sx > 0 ? 16.4 : -20.4), rod_y - (cradle_half_y - 2), rod_z[0] - 6])
                        cube([4, (cradle_half_y - 2) * 2, rod_z[1] - rod_z[0] + 12]);
                translate([x_pen - finger_x, rod_y - 4, rod_mid_z - 3])
                    cube([finger_x - 12, 8, 6]);
                translate([boss_x0 - 4, rod_y + 2, screw_z[0] - 7])
                    cube([
                        boss[1] - boss[0] + 8,
                        boss_y0 - (rod_y + 2),
                        screw_z[1] - screw_z[0] + 14
                    ]);
                translate([ear_x0, boss_y0, screw_z[0] - 6])
                    cube([ear_t, boss_y1 - boss_y0, screw_z[1] - screw_z[0] + 12]);
                translate([clamp_x0, pulley_y - 11, ceil_tip_z + grip_tooth])
                    cube([clamp_x1 - clamp_x0, 22, 8]);
                translate([x_pen - 8, pulley_y + 8, rod_z[0] + 4])
                    cube([16, rod_y - 13.4 - (pulley_y + 8), 6]);
                for (i = [floor(clamp_x0 / belt_pitch) : ceil(clamp_x1 / belt_pitch)]) {
                    tx = i * belt_pitch + belt_pitch / 2;
                    if (tx > clamp_x0 + 1 && tx < clamp_x1 - 1)
                        translate([tx - 0.22, pulley_y - (belt_w - 0.8) / 2, ceil_tip_z])
                            cube([0.44, belt_w - 0.8, grip_tooth + 0.6]);
                }
                translate([clamp_x0, pulley_y - 11, lid_tip_z - grip_tooth])
                    cube([
                        clamp_x1 - clamp_x0,
                        22,
                        (ceil_tip_z + grip_tooth) - (lid_tip_z - grip_tooth)
                    ]);
            }
            for (z = rod_z) {
                s = z > rod_z[0] + 1 ? 1 : -1;
                translate([x_pen - 12.5, rod_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = 16, h = 25, $fn = 28);
                translate([x_pen, rod_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = 10, h = 48, center = true, $fn = 20);
                translate([x_pen - win_half_x, rod_y - win_half_y, s > 0 ? z + 7.6 : z - 16])
                    cube([win_half_x * 2, win_half_y * 2, 8.4]);
                translate([x_pen - 12.5, rod_y - 8, s > 0 ? z : z - 16])
                    cube([25, 16, 16]);
                for (sy = [-1, 1])
                    translate([x_pen, rod_y + sy * plate_screw_dy, s > 0 ? z - 0.6 : z - 7.8])
                        cylinder(d = 2.4, h = 8.4, $fn = 12);
            }
            translate([clamp_x0 - 1, pulley_y - belt_w / 2 - 0.6, lid_tip_z - grip_tooth - 1])
                cube([
                    clamp_x1 - clamp_x0 + 2,
                    belt_w + 1.2,
                    (ceil_tip_z - 0.15) - (lid_tip_z - grip_tooth - 1)
                ]);
            for (z = screw_z)
                translate([ear_x0 - 1, screw_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = 3.4, h = ear_t + 2, $fn = 14);
            for (sy = [-1, 1])
                translate([x_pen, pulley_y + sy * 8, lid_tip_z - grip_tooth - 1])
                    cylinder(d = 2.4, h = 10, $fn = 12);
        }
    if (hardware) {
        for (z = rod_z) {
            translate([x_pen, rod_y, z])
                rotate([0, 0, 90])
                    lm8uu();
            x_bearing_plate(z);
        }
        for (z = screw_z)
            color(steel) {
                translate([ear_x0, screw_y, z])
                    rotate([0, -90, 0])
                        cylinder(d = 5.5, h = 2.2, $fn = 6);
                translate([ear_x0, screw_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = 3, h = ear_t + (boss[1] - boss[0]), $fn = 12);
            }
    }
}

module x_gt2_tooth() {
    rotate([0, 0, 90])
        gt2_tooth();
}

module x_belt_lid(screws = true) {
    color(orange)
        union() {
            difference() {
                translate([clamp_x0, pulley_y - 11, lid_tip_z - grip_tooth - lid_h])
                    cube([clamp_x1 - clamp_x0, 22, lid_h]);
                for (sy = [-1, 1])
                    translate([x_pen, pulley_y + sy * 8, lid_tip_z - grip_tooth - lid_h - 1])
                        cylinder(d = 3.4, h = lid_h + 2, $fn = 12);
            }
            for (i = [floor(clamp_x0 / belt_pitch) : ceil(clamp_x1 / belt_pitch)]) {
                x = i * belt_pitch + belt_pitch / 2;
                if (x > clamp_x0 + 1 && x < clamp_x1 - 1)
                    translate([x - 0.5, pulley_y - (belt_w - 0.4) / 2, lid_tip_z - grip_tooth - 0.2])
                        cube([1.0, belt_w - 0.4, grip_tooth + 0.7]);
            }
        }
    if (screws)
        for (sy = [-1, 1])
            color(steel)
                translate([x_pen, pulley_y + sy * 8, lid_tip_z - grip_tooth - lid_h - 2.2])
                    cylinder(d = 5.5, h = 2.2, $fn = 6);
}

module x_belt() {
    color(black) {
        translate([-pulley_x, pulley_y - belt_w / 2, upper_z])
            cube([pulley_x * 2, belt_w, back_t]);
        translate([-pulley_x, pulley_y - belt_w / 2, lower_z - back_t])
            cube([pulley_x * 2, belt_w, back_t]);

        for (i = [floor((-pulley_x + 8) / belt_pitch) : ceil((pulley_x - 8) / belt_pitch)]) {
            x = i * belt_pitch;
            if (x > -pulley_x + 8 && x < pulley_x - 8) {
                translate([x, pulley_y, upper_z + tooth_embed])
                    rotate([180, 0, 0])
                        x_gt2_tooth();
                translate([x, pulley_y, lower_z - tooth_embed])
                    x_gt2_tooth();
            }
        }

        for (side = [-1, 1]) {
            steps = 14;
            r = pitch_r + 0.45;
            r_base = pitch_r + tooth_embed;
            dang = belt_pitch / pitch_r * (180 / PI);
            for (n = [0 : steps - 1]) {
                a0 = 16 + n * (148 / steps);
                a1 = 16 + (n + 1) * (148 / steps);
                hull() {
                    translate([
                        side * pulley_x + side * r * sin(a0),
                        pulley_y,
                        rod_z[0] + r * cos(a0)
                    ])
                        cube([0.7, belt_w, 0.7], center = true);
                    translate([
                        side * pulley_x + side * r * sin(a1),
                        pulley_y,
                        rod_z[0] + r * cos(a1)
                    ])
                        cube([0.7, belt_w, 0.7], center = true);
                }
            }
            for (a = [20 : dang : 160])
                translate([
                    side * pulley_x + side * sin(a) * r_base,
                    pulley_y,
                    rod_z[0] + cos(a) * r_base
                ])
                    rotate([0, side > 0 ? 180 + a : 180 - a, 0])
                        x_gt2_tooth();
        }
    }
}

module x_hardware() {
    translate([-pulley_x, face_y - nema / 2, rod_z[0]])
        rotate([0, 0, -90])
            nema17();
    translate([-pulley_x, pulley_y, rod_z[0]])
        rotate([0, 0, 90])
            gt2_pulley();
    translate([pulley_x, pulley_y, rod_z[0]])
        rotate([0, 0, 90])
            idler_pulley();

    for (sx = [-1, 1], sz = [-1, 1]) {
        translate([-pulley_x + sx * nema_pitch / 2, face_y + plate_t, rod_z[0] + sz * nema_pitch / 2]) {
            rotate([-90, 0, 0])
                color(steel) cylinder(d = 5.5, h = 2.2, $fn = 6);
            rotate([90, 0, 0])
                color(steel) cylinder(d = 3, h = plate_t + 6, $fn = 12);
        }
    }

    color(steel) {
        translate([pulley_x, pulley_y - cheek_outer - 3.2, rod_z[0]])
            rotate([-90, 0, 0])
                cylinder(d = 8.5, h = 3.2, $fn = 6);
        translate([pulley_x, pulley_y - cheek_outer - 3.2, rod_z[0]])
            rotate([-90, 0, 0])
                cylinder(d = 5, h = cheek_outer * 2 + 8, $fn = 14);
    }
    color(zinc)
        translate([pulley_x, pulley_y + cheek_outer, rod_z[0]])
            rotate([-90, 0, 0])
                hex_nut(8, 4.2, 5.2);

    x_belt();
}

module x_brace(right = true, front = true) {
    s = right ? 1 : -1;
    face = y_post_outer();
    cy = front ? y_post_y()[0] : y_post_y()[1];
    y_flange = front ? tower_y0 - 14 : tower_y1;
    pad = 5;
    tx0 = s > 0 ? tower_xi : -tower_xi - 16;
    color(orange)
        difference() {
            union() {
                translate([s > 0 ? face : -face - pad, cy - 10, 6])
                    cube([pad, 20, 36]);
                translate([tx0, front ? y_flange - pad : y_flange + 14, 6])
                    cube([16, pad, 36]);
                hull() {
                    translate([s > 0 ? face : -face - pad, front ? cy + 2 : cy - 10, 30])
                        cube([pad, 8, 12]);
                    translate([tx0, front ? y_flange - pad : y_flange + 14, 30])
                        cube([12, pad, 12]);
                }
            }
            for (z = y_post_screw_z()) {
                translate([s * (face + pad + 1), cy, z])
                    rotate([0, s > 0 ? -90 : 90, 0])
                        cylinder(d = 3.4, h = pad + 2, $fn = 12);
                translate([
                    s * (tower_xi + 8),
                    front ? y_flange - pad - 1 : y_flange + 14 + pad + 1,
                    z
                ])
                    rotate([front ? -90 : 90, 0, 0])
                        cylinder(d = 3.4, h = pad + 2, $fn = 12);
            }
        }
}

module x_brace_screws() {
    for (right = [true, false], front = [true, false]) {
        s = right ? 1 : -1;
        face = y_post_outer();
        cy = front ? y_post_y()[0] : y_post_y()[1];
        y_head = front ? tower_y0 - 14 - 5 : tower_y1 + 14 + 5;
        for (z = y_post_screw_z()) {
            color(steel) {
                translate([s * (face + 5), cy, z])
                    rotate([0, s > 0 ? 90 : -90, 0])
                        cylinder(d = 5.5, h = 2.2, $fn = 6);
                translate([s * (face + 5), cy, z])
                    rotate([0, s > 0 ? -90 : 90, 0])
                        cylinder(d = 3, h = 16, $fn = 12);
                translate([s * (tower_xi + 8), y_head, z])
                    rotate([front ? 90 : -90, 0, 0])
                        cylinder(d = 5.5, h = 2.2, $fn = 6);
                translate([s * (tower_xi + 8), y_head, z])
                    rotate([front ? -90 : 90, 0, 0])
                        cylinder(d = 3, h = 16, $fn = 12);
            }
        }
    }
}

module x_limit_ledge() {
    color(orange) {
        translate([-ledge_out, -9, -6])
            cube([ledge_out, 18, ledge_t]);
        translate([0, -5.8, -6.8])
            cube([7.6, 11.6, 13.6]);
    }
}

module x_axis() {
    x_tower(true);
    x_tower(false);
    translate([-tower_xi, rod_y, rod_mid_z])
        mirror([1, 0, 0])
            x_limit_ledge();
    x_rods();
    x_carriage();
    x_belt_lid();
    x_hardware();
    for (right = [true, false], front = [true, false])
        x_brace(right, front);
    x_brace_screws();
}

module machine() {
    y_machine();
    x_axis();
    translate(pen_o)
        pen_assembly();
}

module left_tower_print() {
    translate([pulley_x + 30, -face_y, 0])
        x_tower(false);
}

module right_tower_print() {
    translate([-pulley_x + 20, -face_y, 0])
        x_tower(true);
}

module carriage_print() {
    translate([-x_pen, -(pulley_y - 8), -(rod_z[0] - 12)])
        x_carriage(false);
}

if (part == "assembly")
    machine();
else if (part == "left_tower")
    left_tower_print();
else if (part == "right_tower")
    right_tower_print();
else if (part == "carriage")
    carriage_print();
else if (part == "belt_lid")
    translate([-x_pen, -pulley_y, -(lid_tip_z - grip_tooth - lid_h)])
        x_belt_lid(false);
else if (part == "limit_ledge")
    translate([0, 9, 6.8])
        x_limit_ledge();
else if (part == "bearing_plate")
    for (i = [0 : 1]) {
        z = i == 0 ? rod_z[0] : rod_z[1];
        translate([i * 40 - x_pen, -rod_y, i == 0 ? -(z - 11.1) : -(z + 7.7)])
            x_bearing_plate(z, false);
    }
else if (part == "braces") {
    for (i = [0 : 3])
        translate([(i % 2) * 90, floor(i / 2) * 230, -6])
            x_brace(i % 2 == 0, i < 2);
}
