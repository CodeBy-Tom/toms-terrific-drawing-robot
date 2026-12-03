/* [View] */
part = "assembly"; // [assembly, base, lid]
lid_lift = 18; // [0:1:80]

/* [Hidden] */
$fn = 32;
orange = [0.95, 0.40, 0.13];

psu = [129, 98, 38];

wall = 3;
floor_t = 3;
gap_y = 9;
term_gap = 36;
psu_gap = 3;
iec_room = 32;
above = 22;

inner_x = term_gap + psu[0] + psu_gap + iec_room;
inner_y = psu[1] + 2 * gap_y;
inner_z = psu[2] + above;

ledge = 1.6;
lip_h = 1.8;
lid_t = 2.4;
lid_play = 0.35;

iec_cut = [47.6, 28.0];
iec_pitch = 40;
iec_screw = 3.4;

t_body = [16.51, 7.62, 16.51];
p_body = [8.5, 5.08, 2.54];
fit = 0.5;
grip = 1.1;
ledge_rim = 1.4;
seat_t = 1.6;
seat_lift = 20;
seat_overlap = 0.4;
conn_gap = 8;

function conn_body(i) = i == 0 ? t_body : p_body;
function conn_outer(body) = body[1] + fit + 2 * ledge_rim;
function conn_y0() = wall + (inner_y - (conn_outer(t_body) + conn_gap + conn_outer(p_body))) / 2;
function conn_y(i) = i == 0
    ? conn_y0() + ledge_rim
    : conn_y0() + conn_outer(t_body) + conn_gap + ledge_rim;

post_r = 4.5;
post_pilot = 2.5;
post_pilot_h = 8;
lid_screw = 3.4;
lid_head = 6.2;
lid_head_h = 1.2;

vent_d = 5;
vent_pitch = 13;

module shell() {
    outer_x = inner_x + 2 * wall;
    outer_y = inner_y + 2 * wall;
    difference() {
        cube([outer_x, outer_y, floor_t + inner_z + lip_h]);
        translate([wall, wall, floor_t])
            cube([inner_x, inner_y, inner_z + lip_h + 1]);
        translate([wall - ledge, wall - ledge, floor_t + inner_z])
            cube([inner_x + 2 * ledge, inner_y + 2 * ledge, lip_h + 1]);
    }
}

module wall_vents() {
    z = floor_t + inner_z - 8;
    x0 = wall + 16;
    x1 = wall + inner_x - 16;
    n = max(1, floor((x1 - x0) / vent_pitch));
    step = (x1 - x0) / n;
    for (i = [0 : n], side = [0, 1])
        translate([
            x0 + i * step,
            side == 0 ? -1 : wall + inner_y - 1,
            z
        ])
            rotate([-90, 0, 0])
                cylinder(d = vent_d, h = wall + 2);
}

module iec_panel() {
    cx = wall + inner_x + wall / 2;
    cy = wall + inner_y / 2;
    cz = floor_t + inner_z / 2;
    translate([cx, cy, cz])
        cube([wall + 2, iec_cut[0], iec_cut[1]], center = true);
    for (s = [-1, 1])
        translate([wall + inner_x - 1, cy, cz + s * iec_pitch / 2])
            rotate([0, 90, 0])
                cylinder(d = iec_screw, h = wall + 2);
}

module connector_holes() {
    for (i = [0, 1]) {
        b = conn_body(i);
        translate([-1, conn_y(i), floor_t + seat_lift - 0.05])
            cube([wall + 1.2, b[1] + fit, b[2] + fit + 0.05]);
    }
}

module finger_scoops() {
    z = floor_t + inner_z + lip_h;
    for (x = [-2, inner_x + 2 * wall - 10])
        translate([x, wall + inner_y / 2, z])
            rotate([0, 90, 0])
                cylinder(d = 12, h = 12);
}

function post_xy(sx, sy) = [
    wall + (sx ? inner_x - (post_r - 1) : post_r - 1),
    wall + (sy ? inner_y - (post_r - 1) : post_r - 1)
];

module connector_seat(body) {
    d = max(body[0], seat_lift);
    w = body[1] + fit;
    h = body[2] + fit;
    bed_w = w + 2 * grip + 2 * ledge_rim;
    yb = -grip - ledge_rim;
    hull() {
        translate([-seat_overlap, yb, 0])
            cube([0.2, bed_w, seat_lift]);
        translate([d - 0.2, yb, seat_lift - seat_t])
            cube([0.2, bed_w, seat_t]);
    }
    hull() {
        translate([-seat_overlap, -ledge_rim, 0])
            cube([0.2, ledge_rim, seat_lift + h]);
        translate([d - 0.2, yb, seat_lift])
            cube([0.2, ledge_rim, seat_t + 1.2]);
    }
    hull() {
        translate([-seat_overlap, w, 0])
            cube([0.2, ledge_rim, seat_lift + h]);
        translate([d - 0.2, w + grip, seat_lift])
            cube([0.2, ledge_rim, seat_t + 1.2]);
    }
}

module connector_seats() {
    for (i = [0, 1])
        translate([wall, conn_y(i), floor_t])
            connector_seat(conn_body(i));
}

module screw_posts() {
    for (sx = [0, 1], sy = [0, 1]) {
        p = post_xy(sx, sy);
        translate([p[0], p[1], floor_t])
            cylinder(r = post_r, h = inner_z);
    }
}

module post_pilots() {
    z = floor_t + inner_z - post_pilot_h;
    for (sx = [0, 1], sy = [0, 1]) {
        p = post_xy(sx, sy);
        translate([p[0], p[1], z])
            cylinder(d = post_pilot, h = post_pilot_h + 1);
    }
}

module base() {
    difference() {
        union() {
            shell();
            screw_posts();
            connector_seats();
        }
        wall_vents();
        iec_panel();
        connector_holes();
        finger_scoops();
        post_pilots();
    }
}

lid_ox = wall - ledge + lid_play;

module lid_shape() {
    lx = inner_x + 2 * ledge - 2 * lid_play;
    ly = inner_y + 2 * ledge - 2 * lid_play;
    difference() {
        cube([lx, ly, lid_t]);
        inset = 10;
        nx = floor((lx - 2 * inset) / vent_pitch);
        ny = floor((ly - 2 * inset) / vent_pitch);
        ox = (lx - nx * vent_pitch) / 2;
        oy = (ly - ny * vent_pitch) / 2;
        for (i = [0 : nx], j = [0 : ny]) {
            x = ox + i * vent_pitch;
            y = oy + j * vent_pitch;
            if (min([
                for (sx = [0, 1], sy = [0, 1])
                    let (p = post_xy(sx, sy))
                        norm([x - (p[0] - lid_ox), y - (p[1] - lid_ox)])
            ]) > post_r + vent_d)
                translate([x, y, -1])
                    cylinder(d = vent_d, h = lid_t + 2);
        }
        for (sx = [0, 1], sy = [0, 1]) {
            p = post_xy(sx, sy);
            translate([p[0] - lid_ox, p[1] - lid_ox, lid_t - lid_head_h])
                cylinder(d = lid_head, h = lid_head_h + 1);
            translate([p[0] - lid_ox, p[1] - lid_ox, -1])
                cylinder(d = lid_screw, h = lid_t + 2);
        }
    }
}

module lid_placed() {
    translate([
        lid_ox,
        lid_ox,
        floor_t + inner_z - lid_t
    ])
        lid_shape();
}

module assembly() {
    color(orange)
        base();
    color(orange)
        translate([0, 0, lid_lift])
            lid_placed();
}

if (part == "assembly")
    assembly();
else if (part == "base")
    base();
else if (part == "lid")
    lid_shape();
