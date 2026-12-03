/* [View] */
part = "assembly"; // [assembly, guide, holder, guide_rod, spring_rod]

/* [Hidden] */
$fn = 32;

foot_z0 = 14;
foot_t = 5;
rest_z = foot_z0 + foot_t;
bush_h = 14;
face_gap = 13;
top_z0 = rest_z + bush_h + face_gap;
top_z1 = top_z0 + foot_t;
rod_len = top_z1 - foot_z0;

spring_od = 4;
spring_free = 21;
cup_d = 2.5;
spring_down = face_gap + 2 * cup_d;

spine_t = 5;
spine_x0 = -4.5;
spine_x1 = 18;
foot_y1 = 16;

rod_d = 4;
rod_x = 11;
rod_y = 11;
seat_d = 4.4;
slide_d = 4.8;
spring_rod_d = 2;
spring_rod_seat = 2.4;
spring_rod_slide = 2.6;
spring_rod_z0 = foot_z0;

pen_af = 7.8;
hole_af = 8.7;
pen_x = 3;
pen_y = 24;
pen_len = 157;
pen_nose = 18;

holder_x0 = -4.5;
holder_x1 = 16;
holder_y0 = 5;
out_wall = 4;
holder_y1 = pen_y + hole_af / 2 + out_wall;

insert_d = 5.6;

servo_x = 35;
servo_z = (foot_z0 + top_z1) / 2 - 6;
servo_screw = 14;
servo_hole = 1.6;
servo_gap_x = 23.6;
servo_gap_z = 13.0;
mount_x0 = servo_x - servo_screw - 4;
leg_x0 = servo_x + servo_screw + 2.5;
plate_x1 = leg_x0 + spine_t;
plate_y0 = 3.9;
mount_z0 = servo_z - servo_gap_z / 2 - 3;
mount_z1 = servo_z + servo_gap_z / 2 + 3;
notch_d = 7;

boss_x0 = 1.0;
boss_x1 = 11.0;
boss_y0 = -9;
boss_y1 = 0;
mount_screw_y = (boss_y0 + boss_y1) / 2;
mount_screw_z0 = 24;
mount_screw_z1 = 42;

orange = [0.95, 0.40, 0.13];
pen_orange = [0.93, 0.38, 0.05];
steel = [0.78, 0.80, 0.82];
black = [0.14, 0.14, 0.15];
paper_c = [0.97, 0.97, 0.95];

holder_z = rest_z;
spring_len = (top_z0 + cup_d) - (holder_z + bush_h - cup_d);

module hex_prism(af, h) {
    cylinder(d = af / cos(30), h = h, $fn = 6);
}

module pen_hex(af, h) {
    rotate([0, 0, 30])
        hex_prism(af, h);
}

module guide() {
    color(orange)
        difference() {
            union() {
                translate([spine_x0, 0, foot_z0])
                    cube([spine_x1 - spine_x0, spine_t, top_z1 - foot_z0]);
                translate([spine_x1, 0, foot_z0])
                    cube([plate_x1 - spine_x1, plate_y0 + spine_t, foot_t]);
                translate([leg_x0, 0, foot_z0])
                    cube([plate_x1 - leg_x0, plate_y0 + spine_t, mount_z1 - foot_z0]);
                translate([mount_x0, plate_y0, mount_z0])
                    cube([plate_x1 - mount_x0, spine_t, mount_z1 - mount_z0]);
                translate([spine_x0, 0, foot_z0])
                    cube([spine_x1 - spine_x0, foot_y1, foot_t]);
                translate([spine_x0, 0, top_z0])
                    cube([spine_x1 - spine_x0, foot_y1, foot_t]);
                translate([boss_x0, boss_y0, foot_z0])
                    cube([boss_x1 - boss_x0, -boss_y0, 48 - foot_z0]);
            }

            translate([rod_x, rod_y, foot_z0 - 1])
                cylinder(d = seat_d, h = rod_len + 2, $fn = 24);

            translate([0, rod_y, top_z0 - 0.1])
                cylinder(d = spring_od + 1.0, h = cup_d + 0.1, $fn = 20);
            translate([0, rod_y, foot_z0 - 1])
                cylinder(d = spring_rod_seat, h = rod_len + 2, $fn = 16);

            translate([servo_x - servo_gap_x / 2, plate_y0 - 1, servo_z - servo_gap_z / 2])
                cube([servo_gap_x, spine_t + 2, servo_gap_z]);
            for (sx = [-1, 1])
                translate([servo_x + sx * servo_screw, plate_y0 - 1, servo_z])
                    rotate([-90, 0, 0])
                        cylinder(d = servo_hole, h = spine_t + 2, $fn = 14);

            for (z = [mount_screw_z0, mount_screw_z1])
                translate([boss_x0 - 1, mount_screw_y, z])
                    rotate([0, 90, 0])
                        cylinder(d = 2.4, h = boss_x1 - boss_x0 + 2, $fn = 14);
        }
}

module holder() {
    color(orange)
        difference() {
            translate([holder_x0, holder_y0, 0])
                cube([holder_x1 - holder_x0, holder_y1 - holder_y0, bush_h]);

            translate([rod_x, rod_y, -1])
                cylinder(d = slide_d, h = bush_h + 2, $fn = 24);

            translate([0, rod_y, bush_h - cup_d])
                cylinder(d = spring_od + 1.0, h = cup_d + 1, $fn = 20);
            translate([0, rod_y, -1])
                cylinder(d = spring_rod_slide, h = bush_h + 2, $fn = 16);

            translate([pen_x, pen_y, -1])
                hex_prism(hole_af, bush_h + 2);

            translate([pen_x, pen_y + hole_af / 2 - 0.4, bush_h / 2])
                rotate([-90, 0, 0])
                    cylinder(d = insert_d, h = out_wall + 1.4, $fn = 28);

            translate([holder_x1 - notch_d, rod_y + slide_d / 2 + 1.2, 2.5])
                cube([notch_d + 1, holder_y1 - 2.5 - (rod_y + slide_d / 2 + 1.2), bush_h - 5]);
        }
}

module guide_rod() {
    cylinder(d = rod_d, h = rod_len, $fn = 20);
}

module spring_rod() {
    cylinder(d = spring_rod_d, h = top_z1 - spring_rod_z0, $fn = 16);
}

module rods() {
    color(orange) {
        translate([rod_x, rod_y, foot_z0])
            guide_rod();
        translate([0, rod_y, spring_rod_z0])
            spring_rod();
    }
}

module coil(r, wire, h, turns) {
    steps = turns * 8;
    for (i = [0 : steps - 1]) {
        hull() {
            translate([r * cos(i * 45), r * sin(i * 45), h * i / steps])
                sphere(d = wire, $fn = 6);
            translate([r * cos((i + 1) * 45), r * sin((i + 1) * 45), h * (i + 1) / steps])
                sphere(d = wire, $fn = 6);
        }
    }
}

module spring() {
    color(steel)
        translate([0, rod_y, holder_z + bush_h - cup_d])
            coil((spring_od - 0.6) / 2, 0.6, spring_len, 8);
}

module stabilo() {
    translate([pen_x, pen_y, 0.2]) {
        color([0.15, 0.15, 0.16])
            cylinder(d = 1.1, h = 2.2, $fn = 12);
        color([0.72, 0.74, 0.76])
            translate([0, 0, 1.6])
                cylinder(d = 2.2, h = 8, $fn = 16);
        color(pen_orange)
            translate([0, 0, 8])
                rotate([0, 0, 30])
                    cylinder(d1 = 2.4, d2 = pen_af / cos(30), h = pen_nose - 8, $fn = 6);
        color(pen_orange)
            translate([0, 0, pen_nose])
                pen_hex(pen_af, pen_len - pen_nose);
        color([0.95, 0.95, 0.94])
            translate([0, 0, pen_len - 34])
                pen_hex(pen_af + 0.3, 3.2);
    }
}

module sg90() {
    color(black) {
        translate([servo_x - 11.2, plate_y0 - 22.6, servo_z - 6.1])
            cube([22.4, 22, 12.2]);
        translate([servo_x - 16, plate_y0 - 2.5, servo_z - 6.1])
            cube([32, 2.5, 12.2]);
    }
    color([0.55, 0.56, 0.58])
        translate([servo_x, plate_y0 - 1, servo_z])
            rotate([-90, 0, 0])
                cylinder(d = 4.6, h = 10, $fn = 16);
}

module paper() {
    color(paper_c)
        translate([-28, pen_y - 18, -0.25])
            cube([56, 36, 0.25]);
}

module pen_parts() {
    guide();
    translate([0, 0, holder_z])
        holder();
    rods();
    spring();
    sg90();
}

module assembly() {
    pen_parts();
    paper();
}

function pen_tip() = [pen_x, pen_y, 0];
function pen_mount_screws() = [mount_screw_y, mount_screw_z0, mount_screw_z1];
function pen_boss() = [boss_x0, boss_x1, boss_y0, boss_y1];
module pen_assembly() { pen_parts(); }
module pen_body() { stabilo(); }

module guide_print() {
    translate([0, 0, -foot_z0])
        guide();
}

if (part == "assembly")
    assembly();
else if (part == "guide")
    guide_print();
else if (part == "holder")
    holder();
else if (part == "guide_rod")
    guide_rod();
else if (part == "spring_rod")
    spring_rod();
