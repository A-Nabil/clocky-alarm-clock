// =====================================================================
//  Desk alarm clock enclosure for the LCDWIKI ES3C28P
//  (2.8" ESP32-S3 IPS display, 240x320, capacitive touch)
//
//  Ball with a big "bite" scooped out of the front (wider than tall, so the
//  front looks curved from the side). The bite is lined with a black bezel
//  that holds the screen, and the whole face looks up by `tilt` degrees.
//  Big snooze button on top, speaker behind a grille in the side, next to
//  the board's SPEAKER socket. The ball splits into a front half (body) and a back half
//  (lid) along a seam square to the face, held by 3 x M3 screws.
//
//  Parts (set `part` below, F6 render, then File > Export > STL):
//    "body"      - front half (shell colour), exported seam face down, no supports
//    "bezel"     - black lining of the bite, holds the board,
//                  exported flat back down, no supports
//    "lid"       - back half with speaker mount + switch tower,
//                  exported back face down, no supports
//    "button"    - top snooze button, exported flat top down. With
//                  button_style = "snap" (the default) it is ONE piece:
//                  push it into the hole from the outside until its three
//                  hooks click in. The other styles use a plain plunger
//                  that goes in from the outside and is held by the clip
//    "clip"      - U-shaped clip that slides into the button's groove
//    "switch_adapter" - lets a small switch (6 x 6 mm) sit in the pocket
//                  made for the 12 x 12 mm one, raised so the button still
//                  reaches it. Exported flat side down, no supports
//    "dial"      - big round cap that is glued onto the button
//                  (button_style = "dial"): a low white puck that follows
//                  the curve of the ball. Exported top face down, no supports
//    "hat"       - cap-shaped alternative (button_style = "hat"): brim to
//                  the front, round badge with an M, two eyes. Exported
//                  standing on its flat underside, no supports
//    "fit_test"  - a flat plate the size of the board, cut from the bezel
//                  (window, glass pocket, screw holes, mic hole), exported
//                  front face down: print this FIRST
//    "all"       - every printable part on one plate (233 x 215 mm), each
//                  the right way up for printing
//    "button_set" - the dial, the button and the clip on one small plate
//    "assembled" - preview only; tick the show_* boxes in the Customizer
//                  (Window > Customizer) to show or hide each part
//    "check"     - shows only where parts collide: an empty render means
//                  everything fits (render with F6)
//
//  Coordinates (face frame, before the tilt): centre of the ball = origin,
//    y = up, z = depth (- towards the face, + towards the back),
//    x = width (+x is on your LEFT when you face the screen).
//  The finished clock is this frame rotated back by `tilt` about x.
//  Screen orientation (seen from the front): USB-C end of the PCB on the
//  RIGHT, MIC end on the LEFT (set usb_on_right = false to swap).
//  Board numbers come from LCDWIKI's ES3C28P outline drawing (V1.0).
// =====================================================================

/* [View] */
part = "assembled"; // [assembled, all, button_set, body, bezel, lid, button, clip, dial, hat, switch_adapter, fit_test, check]
show_body   = true;
show_bezel  = true;
show_lid    = true;
show_button = true;
show_board  = true;
save_filament = true;  // hollow out the bezel, switch tower and button (hidden, no supports needed)
$fn = 96;

/* [Board] */
// ---------------- Board: LCDWIKI ES3C28P outline drawing ----------------
usb_on_right    = true;   // USB-C port on your right when you face the screen
pcb_w           = 86;     // long side
pcb_h           = 50;     // short side
pcb_t           = 1.6;
pcb_r           = 3.5;    // PCB corner radius
glass_stack     = 4.3;    // touch glass + LCD + glue in front of the PCB
back_parts      = 4.7;    // tallest part on the back of the PCB
glass_w         = 69.2;
glass_h         = 50;
glass_from_mic  = 8.22;   // PCB edge (MIC end) -> start of the glass
active_from_mic = 11.12;  // PCB edge (MIC end) -> start of the visible area
active_w        = 57.6;
active_h        = 43.2;
hole_inset      = 4;      // PCB mounting-hole centres from the PCB edges
use_mic_hole    = true;
mic_u           = 4.2;    // mic port, from the MIC end edge
mic_v           = 11;     // mic port, from the PCB bottom edge
usb_v           = 23.1;   // USB-C centre, from the PCB bottom edge
usb_above_pcb   = 1.6;    // USB-C centre height above the PCB back face
plug_room       = 6;      // 1.25 mm plugs sticking out past the long edges (only used by "check")
plug_top_u      = [16, 40];  // UART + BAT sockets, from the MIC end
plug_bottom_u   = [30, 74];  // SPEAKER, I2C and IO sockets, from the MIC end

/* [Ball] */
// ---------------- Ball ----------------
R            = 56.5;   // outer radius (113 mm ball); much smaller and the board won't fit
wall         = 2.0;    // shell thickness (5 lines with a 0.4 mm nozzle)
tilt         = 15;     // the face looks up by this much
back_cut     = 46;     // flat back face, distance from the centre (more = smaller flat, steeper print overhang)
base_cut     = 50.5;   // flat bottom, distance below the centre
bowl_depth   = 16;     // how far the bowl drops from where it turns forward down to the screen
rim_w        = 50;     // half-width of the bowl where it turns forward (sets the opening)
rim_h        = 40;     // half-height of the same
bowl_steps   = 48;     // smoothness of the bowl's curve (more = smoother, slower to render)
bowl_slope   = 0.5;    // 0 = leaves the screen flat (wide print steps), 1 = straight cone; 0.5 starts at about 22 degrees
core_t       = 0.8;    // the bezel stays solid under the shallow part of the bowl (0 = screen, 1 = rim)
plate_t      = 1.5;    // bezel thickness in front of the glass
lip_w        = 3;      // how far the body's lip curls into the bite, over the bezel's edge
lip_t        = 1.2;    // thickness of that lip
collar_len   = 5;      // the bezel hugs the inside of the body this far behind the lip
collar_t     = 2;      // thickness of that collar
collar_gap   = 0.1;    // gap between the collar and the body: snug, so it wedges and centres
bezel_wall   = 1.6;    // bowl lining of the bezel when it is hollowed out (4 lines with a 0.4 mm nozzle)
win_margin   = 1.0;    // window = visible area + this
win_r        = 3;
glass_clear  = 0.3;
gap          = 0.4;    // clearance PCB <-> wall
pcb_pilot    = 2.2;    // for M2.5 self-tapping screws
pcb_pilot_depth = 6;
usb_slot_l   = 14;
usb_slot_t   = 8;

/* [Joint] */
// ---------------- Joint: 3 x M3 screws, driven in from the back ----------------
lug_r           = 46;
lug_d           = 8;
lug_h           = 8;
lug_angles      = [55, 125, 270];
lug_pilot       = 2.5;    // for M3 self-tapping screws
lug_pilot_depth = 10;
lug_access_d    = 7;      // screwdriver hole through the back shell
spigot          = 3;      // locating ring on the lid
spigot_t        = 1.6;
fit_gap         = 0.2;

/* [Speaker] */
// ---------------- Speaker (measure yours) ----------------
// the speaker stands against a grille in the side of the back half, on the
// same side as the board's SPEAKER socket; its back is glued to a plate
spk_w       = 40;      // long side (vertical)
spk_h       = 28;
spk_t       = 10;
spk_clear   = 0.4;
spk_angle   = 25;      // how far the speaker turns from the side towards the back
spk_y       = 0;
spk_back_t  = 2.5;     // plate behind the speaker
spk_cable_len = 50;    // speaker cable, speaker to plug
spk_socket_u  = 67.75; // SPEAKER socket on the board, from the MIC end

/* [Button] */
// ---------------- Top button + 12x12 tactile switch ----------------
btn_tilt    = 20;      // button axis, degrees back from the face frame's vertical
btn_hole_d  = 26;
neck_d      = 25;
flange_d    = 32;      // outer diameter of the clip that keeps the button in
flange_t    = 1.5;     // room for the clip under the seat
clip_t      = 1.2;     // clip thickness
groove_d    = 20;      // button diameter inside the clip's groove
button_style = "snap"; // [snap, dial, hat, dome]
hat_button  = button_style == "dial" || button_style == "hat";   // these two are glued onto a plain plunger
snap_d      = 31;      // snap button: cap diameter
snap_h      = 5.5;     // snap button: cap height in the middle
snap_leg_w  = 6;       // snap button: width of each springy hook
snap_leg_t  = 1.2;     // snap button: thickness of each hook
snap_barb   = 1.3;     // snap button: how far the hooks stick out
snap_wall   = 1.2;     // snap button: thickness of the cap's top and rim (it is hollow inside)
snap_stem_d = 5;       // snap button: pillar that presses the switch
dial_d      = 42;      // dial diameter
dial_h      = 7;       // dial thickness in the middle
hat_d       = 34;      // cap diameter
hat_band    = 3;       // height of the straight band at the bottom of the cap
hat_brim    = 13;      // how far the brim sticks out at the front
hat_gap     = 1.0;     // space between the cap and the ball, so the button can travel
hat_socket  = 2;       // how deep the plunger sits in the cap
seat_d      = 36;
stem_d      = 7;
stem_len    = 3;
dome_h      = 6;
dome_r      = 4;
pre_gap     = 0.3;     // free play before the switch clicks
sw_h        = 7.3;     // 12x12x7.3 tactile switch, base to actuator top
sw_pocket   = 2;       // pocket depth for the switch body
sw_pocket_w = 12.4;
small_sw_w  = 6;       // switch_adapter: body of the small switch you use (6 x 6 mm)
small_sw_h  = 3.85;    // switch_adapter: its height, bottom of the body to the top of its button
small_sw_seat = 1.2;   // switch_adapter: how deep the small switch sits in it
blk_w       = 18;
blk_h       = 10;

/* [Hidden] */
// ---------------- Derived ----------------
Ri       = R - wall;
in_floor = -base_cut + wall;
z_in     = back_cut - wall;                        // inner face of the back
pcb_cx   = pcb_w/2 - active_from_mic - active_w/2; // puts the visible area on the face axis
px0      = pcb_cx - pcb_w/2;                       // MIC end of the PCB (on your right)
px1      = pcb_cx + pcb_w/2;                       // USB end of the PCB (on your left)
py0      = -pcb_h/2;
corner   = norm([px1 - pcb_r, pcb_h/2 - pcb_r]) + pcb_r + gap;
z_pcb    = -sqrt(Ri*Ri - corner*corner) + 0.3;     // PCB front = bezel back, as far forward as the PCB fits
z_glass  = z_pcb - glass_stack;
z_floor  = z_glass - plate_t;
z_pcb_back = z_pcb + pcb_t;
win_w    = active_w + win_margin;
win_h    = active_h + win_margin;
seat_z   = sqrt(Ri*Ri - seat_d*seat_d/4) - 0.3;    // flat seat for the button flange, along its axis
stem_z   = seat_z - flange_t - stem_len;           // stem tip, along the button axis
sw_base  = stem_z - pre_gap - sw_h;
blk_top  = sw_base + sw_pocket;
neck_top = R - stem_z;                             // outer surface, in button coordinates
foot_y1  = sqrt(pow(Ri-1, 2) - z_in*z_in - blk_w*blk_w/4);

assert(rim_w > win_w/2 && rim_h > win_h/2, "the bowl's rim must be bigger than the window");

// speaker: front face as far out as the shell allows, on the socket's side
sock0     = [px0 + spk_socket_u, py0, z_pcb_back + 2];
sock      = usb_on_right ? [-sock0[0], -sock0[1], sock0[2]] : sock0;
spk_side  = sock[0] >= 0 ? 1 : -1;
spk_rot   = spk_side * (90 - spk_angle);
spk_r     = sqrt(pow(Ri-0.5, 2) - pow(spk_w/2+spk_clear, 2) - pow(spk_h/2+spk_clear, 2));
// how far the speaker cable has to reach, with the two halves closed
cable_run = norm(sock - [(spk_r-spk_t/2)*sin(spk_rot), spk_y+spk_w/2, (spk_r-spk_t/2)*cos(spk_rot)]);
echo(str("Speaker cable: needs about ", round(cable_run), " mm in a straight line, you have ", spk_cable_len, " mm"));
if (cable_run > spk_cable_len)
    echo("WARNING: speaker cable too short with the ball closed; extend it or move the speaker");

pcb_holes = [[hole_inset, hole_inset], [pcb_w-hole_inset, hole_inset],
             [hole_inset, pcb_h-hole_inset], [pcb_w-hole_inset, pcb_h-hole_inset]];

// ---------------- Helpers ----------------
module rr2d(w, h, r) { offset(r=r) square([w-2*r, h-2*r], center=true); }

module slab(z0, z1) { translate([-2*R, -2*R, z0]) cube([4*R, 4*R, z1-z0]); }

// everything above a level floor (the clock sits on a flat table)
module above(y) { rotate([-tilt, 0, 0]) translate([-2*R, y, -2*R]) cube(4*R); }

module ball() {
    intersection() { sphere(r=R); slab(-R-1, back_cut); above(-base_cut); }
}

module hollow(z0, z1) {
    intersection() { sphere(r=Ri); slab(z0, z1); above(in_floor); }
}

// The bite is a bowl lofted from the edge of the window (t = 0) out to the rim
// (t = 1). Its profile is a quarter circle blended with a straight slope
// (bowl_slope), so it never lies flat enough to print as wide terraces, and it
// is steep where it turns forward, then runs straight out through the front.
function bowl_t(i) = sin(90*i/bowl_steps);        // finer steps where it curves most
function bowl_z(t) = z_floor - bowl_depth*((1-bowl_slope)*(1 - sqrt(max(0, 1 - t*t))) + bowl_slope*t);
function bowl_w(t) = win_w/2 + (rim_w - win_w/2)*t;
function bowl_h(t) = win_h/2 + (rim_h - win_h/2)*t;
function bowl_r(t) = win_r + (0.9*rim_h - win_r)*t;

module bowl_shape(t, d=0) offset(r=d) rr2d(2*bowl_w(t), 2*bowl_h(t), bowl_r(t));

module bowl_layer(t, d, z) translate([0, 0, z + d]) linear_extrude(0.01) bowl_shape(t, d);

module bite() { bite_off(0); }

// the bite's surface pushed back into the material by about d
module bite_off(d) {
    for (i = [0:bowl_steps-1]) hull() {
        bowl_layer(bowl_t(i), d, bowl_z(bowl_t(i)));
        bowl_layer(bowl_t(i+1), d, bowl_z(bowl_t(i+1)));
    }
    hull() {
        bowl_layer(1, d, bowl_z(1));
        bowl_layer(1, d, -R-2);
    }
}

// band near the shell, between two distances from the centre of the ball
module band(r0, r1) difference() { sphere(r=r1); sphere(r=r0); }

// board features: turned 180 degrees in the face when USB-C is on the right
module board_frame() { rotate([0, 0, usb_on_right ? 180 : 0]) children(); }

// local +z = out through the speaker grille, y = along the speaker's long side
module spk_frame() { rotate([0, spk_rot, 0]) translate([0, spk_y, 0]) children(); }

// local +z = button axis, tilted back by btn_tilt
module btn_frame() { rotate([btn_tilt, 0, 0]) rotate([-90, 0, 0]) children(); }

function lug_xy(a, r=lug_r) = [r*cos(a), r*sin(a)];

module usb_cut() board_frame() {
    translate([px1-1, py0 + usb_v, z_pcb_back + usb_above_pcb])
        rotate([0, 90, 0]) linear_extrude(R - px1 + 2)
            rr2d(usb_slot_t, usb_slot_l, 2);
}

// lugs hang off the wall with a 45 degree gusset
module body_lugs() {
    for (a = lug_angles) hull() {
        translate([each lug_xy(a), -lug_h]) cylinder(d=lug_d, h=lug_h);
        translate([each lug_xy(a, Ri+1), z_pcb+0.5]) cylinder(d=lug_d, h=-z_pcb-spigot-1);
    }
}

module lid_lugs() {
    for (a = lug_angles) hull() {
        translate([each lug_xy(a), 0]) cylinder(d=lug_d, h=lug_h);
        translate([each lug_xy(a, Ri+1), spigot+0.5]) cylinder(d=lug_d, h=2*lug_h-spigot-0.5);
    }
}

module spigot_ring() {
    ro = sqrt(Ri*Ri - spigot*spigot) - fit_gap;
    difference() {
        intersection() {
            union() {
                translate([0, 0, -spigot]) linear_extrude(spigot+0.01)
                    difference() { circle(r=ro); circle(r=ro-spigot_t); }
                // collar that ties the ring into the shell
                linear_extrude(2) difference() { circle(r=Ri+1); circle(r=ro-spigot_t); }
            }
            above(in_floor+fit_gap);
        }
        // notches for the body lugs
        for (a = lug_angles) translate([each lug_xy(a, Ri), -spigot-1]) cylinder(d=lug_d+8, h=spigot+2);
    }
}

// ---------------- Body (front half, shell colour) ----------------
module body() {
    difference() {
        union() {
            difference() {
                intersection() { ball(); slab(-R-1, 0); }
                hollow(-R-1, 1);
            }
            intersection() { ball(); body_lugs(); }
            // lip: the shell curls into the bite and covers the edge of the bezel
            intersection() { band(Ri-lip_w, Ri+0.01); bite_off(lip_t); slab(-R-1, 0); }
        }
        bite();
        usb_cut();
        for (a = lug_angles)
            translate([each lug_xy(a), -lug_pilot_depth]) cylinder(d=lug_pilot, h=lug_pilot_depth+1, $fn=24);
    }
}

// ---------------- Bezel (black lining of the bite, holds the board) ----------------
// slides into the body from the back; glue it in a few spots
module bezel(hollow=save_filament) union() {
    bezel_collar();
    difference() {
        intersection() { sphere(r=Ri-fit_gap); slab(-R-1, z_pcb); above(in_floor+fit_gap); }
        bite();
        // step that tucks in behind the body's lip
        intersection() { band(Ri-lip_w-fit_gap, R); bite_off(lip_t+fit_gap); }
        // window
        translate([0, 0, z_floor-1]) linear_extrude(plate_t+1.02) rr2d(win_w, win_h, win_r);
        board_frame() {
            // pocket for the glass
            translate([px0+glass_from_mic-glass_clear, py0-glass_clear, z_glass])
                cube([glass_w+2*glass_clear, glass_h+2*glass_clear, glass_stack+1]);
            if (use_mic_hole)
                translate([px0+mic_u, py0+mic_v, -R]) cylinder(d=2, h=R+z_pcb+1, $fn=24);
            for (h = pcb_holes)
                translate([px0+h[0], py0+h[1], z_pcb-pcb_pilot_depth]) cylinder(d=pcb_pilot, h=pcb_pilot_depth+1, $fn=24);
            // room for the USB-C plug
            translate([px1, py0+usb_v-usb_slot_l/2, z_pcb_back+usb_above_pcb-usb_slot_t/2])
                cube([R, usb_slot_l, usb_slot_t]);
        }
        if (hollow) bezel_hollow();
    }
}

// ring just behind the body's lip that hugs the inside of the body wall; pushed
// forward it wedges against the narrowing wall, so the bezel sits tight and centred
module bezel_collar() difference() {
    intersection() {
        band(Ri-collar_gap-collar_t, Ri-collar_gap);
        bite_off(lip_t+fit_gap+collar_len);
        slab(-R, z_pcb);
    }
    bite_off(lip_t+fit_gap);
}

// everything behind the bowl lining goes, except the plate around the glass and the
// screw bosses: fewer surfaces means less plastic, since the slicer prints every
// surface as solid walls
module bezel_hollow() difference() {
    intersection() { sphere(r=R); slab(-R, z_pcb+1); }
    bite_off(bezel_wall);
    intersection() { band(Ri-lip_w-3, R); bite_off(lip_t+fit_gap+bezel_wall); }
    // stays solid: under the shallow part of the bowl, around the glass pocket and the screw holes
    translate([0, 0, -R]) linear_extrude(R+z_pcb+2) {
        bowl_shape(core_t);
        board_frame() translate([px0+glass_from_mic+glass_w/2, 0])
            square([glass_w+2*glass_clear+2*bezel_wall, glass_h+2*glass_clear+2*bezel_wall], center=true);
        board_frame() for (h = pcb_holes) translate([px0+h[0], py0+h[1]]) circle(d=pcb_pilot+2*bezel_wall+1, $fn=24);
    }
}

// ---------------- Lid (back half) ----------------
module tower() {
    hull() {
        btn_frame() translate([-blk_w/2, -blk_w/2, blk_top-blk_h]) cube([blk_w, blk_w, blk_h]);
        translate([-blk_w/2, foot_y1-blk_w, z_in-0.01]) cube([blk_w, blk_w, 0.01]);
    }
}

// hollow inside the tower, closed by the back of the lid
module tower_core() {
    cw = blk_w - 2*wall;
    intersection() {
        sphere(r=Ri-1);
        hull() {
            btn_frame() translate([-cw/2, -cw/2, blk_top-blk_h+wall]) cube([cw, cw, 0.01]);
            translate([-cw/2, foot_y1-blk_w+wall, z_in-0.01]) cube([cw, cw, 0.01]);
        }
    }
}

module switch_cut() btn_frame() {
    translate([-sw_pocket_w/2, -sw_pocket_w/2, sw_base]) cube([sw_pocket_w, sw_pocket_w, sw_h+pre_gap+0.01]);
    // slots for the switch legs
    for (s = [-1, 1]) translate([s*6.25-1, -sw_pocket_w/2, sw_base-4]) cube([2, sw_pocket_w, 4.01]);
}

// plate for the speaker's back, held by two rails from the shell past the ends of the speaker
module spk_mount() spk_frame() {
    zb = spk_r - spk_t - spk_clear;   // back face of the speaker
    translate([-(spk_h/2-2), -(spk_w/2+spk_clear+2), zb-spk_back_t])
        cube([spk_h-4, spk_w+2*spk_clear+4, spk_back_t]);
    for (s = [-1, 1])
        translate([-(spk_h/2-4), s > 0 ? spk_w/2+spk_clear : -(spk_w/2+spk_clear+2), zb-spk_back_t])
            cube([spk_h-8, 2, R]);
}

module lid() {
    difference() {
        union() {
            difference() {
                intersection() { ball(); slab(0, back_cut+1); }
                hollow(-1, z_in);
            }
            spigot_ring();
            intersection() { ball(); lid_lugs(); }
            // flat seat for the button flange
            intersection() {
                ball(); slab(0.3, back_cut);
                btn_frame() translate([0, 0, seat_z]) cylinder(d=seat_d, h=R);
            }
            // switch tower under the top button
            intersection() { sphere(r=R-0.5); tower(); }
            intersection() { ball(); slab(0.5, back_cut); spk_mount(); }
        }
        btn_frame() translate([0, 0, seat_z-0.01]) cylinder(d=btn_hole_d, h=R);
        switch_cut();
        if (save_filament) tower_core();
        // speaker grille
        spk_frame() for (i = [-8:8], j = [-6:6]) {
            gx = i*3.4 + (j%2 == 0 ? 0 : 1.7);
            gy = j*2.95;
            if (pow(gx/((spk_w-5)/2), 2) + pow(gy/((spk_h-5)/2), 2) <= 1)
                translate([gy, gx, spk_r-1]) cylinder(d=2.3, h=R, $fn=16);
        }
        // screw holes + screwdriver access
        for (a = lug_angles) {
            translate([each lug_xy(a), -1]) cylinder(d=3.4, h=lug_h+2, $fn=24);
            translate([each lug_xy(a), lug_h]) cylinder(d=lug_access_d, h=R, $fn=32);
        }
    }
}

// ---------------- Button (local: z=0 is the stem tip, dome up) ----------------
// The button is pushed in from the outside. A groove just under the lid's seat
// takes the clip, which is slid in from the inside and keeps the button from
// coming out again.
seat_h   = stem_len + flange_t;        // seat plane, in button coordinates
groove_z = seat_h - clip_t - 0.1;      // bottom of the groove
btn_h    = hat_button ? neck_top + hat_gap + hat_socket : neck_top + dome_h;   // full height of the printed button

// round with a flat at the back: keys the cap so its brim points forward
module key2d(d) intersection() { circle(d=d); translate([-d, -(d/2-2)]) square(2*d); }

module button() difference() {
    button_solid();
    // hollow under the dome, open at the stem end (the top when printing); the stem stays a pillar
    if (save_filament) translate([0, 0, 0.29]) difference() {
        cylinder(d=groove_d-2*1.6, h=neck_top-1.6-0.29);
        cylinder(d=stem_d, h=neck_top);
    }
}

module button_solid() {
    cylinder(d=stem_d, h=groove_z);
    translate([0, 0, 0.3]) cylinder(d=neck_d, h=0.41);
    translate([0, 0, 0.7]) cylinder(d1=neck_d, d2=groove_d, h=groove_z-0.7);    // 45 degrees, prints without support
    translate([0, 0, groove_z-0.01]) cylinder(d=groove_d, h=seat_h-groove_z+0.02);
    translate([0, 0, seat_h]) cylinder(d=neck_d, h=neck_top-seat_h);
    if (hat_button) translate([0, 0, neck_top-0.01]) linear_extrude(hat_gap+hat_socket+0.01) key2d(neck_d);
    else translate([0, 0, neck_top-0.01])
        rotate_extrude()
            intersection() {
                square([neck_d/2, dome_h]);
                hull() {
                    square([neck_d/2, dome_h-dome_r]);
                    square([neck_d/2-dome_r, dome_h]);
                    translate([neck_d/2-dome_r, dome_h-dome_r]) circle(r=dome_r);
                }
            }
}

// Cap for the button. Local: z = 0 is its flat underside, +y is the front.
module hat() {
    cr = hat_d/2 + 1.5;                     // the crown bulges a little past the band
    ez = hat_band + 7;                      // badge height
    difference() {
        union() {
            cylinder(d=hat_d, h=hat_band);
            intersection() {                // puffy crown
                translate([0, 0, hat_band+4]) scale([1, 1, 0.6]) sphere(r=cr);
                translate([0, 0, hat_band-0.01]) cylinder(d=3*hat_d, h=hat_d);
            }
            // brim
            linear_extrude(2.4) intersection() {
                translate([0, hat_d/2-6]) scale([1, (hat_brim+6)/(hat_d*0.46)]) circle(d=hat_d*0.92);
                translate([-hat_d, 0]) square(2*hat_d);
            }
            // round badge on the front
            translate([0, 17.6, ez]) rotate([-65, 0, 0]) translate([0, 0, -3]) cylinder(d=12, h=4.2);
            // eyes, with pupils that stand out a little more
            for (s = [-1, 1]) rotate([0, 0, -s*37]) translate([0, cr-0.5, hat_band+4.6]) rotate([-90, 0, 0]) {
                scale([0.72, 1, 1]) cylinder(d=10, h=2.6, center=true);
                translate([-s*0.7, 1, 0]) scale([0.72, 1, 1]) cylinder(d=5, h=3.8, center=true);
            }
        }
        // M sunk into the badge, to fill with paint
        translate([0, 17.6, ez]) rotate([-65, 0, 0]) translate([0, 0, 0.6]) rotate([0, 0, 180]) linear_extrude(1)
            text("M", size=7, font="Liberation Sans:style=Bold", halign="center", valign="center");
        // socket for the plunger; the cone above it prints without support and saves plastic
        translate([0, 0, -0.01]) linear_extrude(hat_socket+0.01) offset(delta=0.2) key2d(neck_d);
        translate([0, 0, hat_socket-0.01]) cylinder(d1=neck_d+0.4, d2=0, h=(neck_d+0.4)/2);
    }
}

// Big round dial for the button, in button coordinates. Its underside follows
// the ball, hat_gap away, so only a thin ring of shadow shows around it.
dial_top = neck_top + hat_gap + dial_h;
module dial() difference() {
    rotate_extrude() polygon([[0, neck_top-1], [dial_d/2, neck_top-10], [dial_d/2, dial_top-4.5],
                              [dial_d/2-0.9, dial_top-2.5], [dial_d/2-3.4, dial_top], [0, dial_top]]);
    translate([0, 0, -stem_z]) sphere(r=R+hat_gap, $fn=128);
    translate([0, 0, neck_top-2]) cylinder(d=neck_d+0.4, h=2+hat_gap+hat_socket);   // socket for the plunger
}

// One-piece button, in button coordinates. A low cap with a bevelled edge and
// an accent ring; its underside follows the ball. Three flat hooks hang from
// inside the cap, pass through the hole and catch behind the lid's seat, and
// three short ribs between them keep the button centred in the hole.
snap_top  = neck_top + hat_gap + snap_h;
snap_root = snap_top - snap_wall;          // the hooks start at the cap's top, to be long and springy
snap_catch = seat_h - 0.15;               // where the hooks catch
module snap_button() {
    lr = neck_d/2 - 0.1;                  // outer face of a hook
    difference() {
        rotate_extrude() polygon([[0, neck_top-1], [snap_d/2, neck_top-9], [snap_d/2, snap_top-4],
                                  [snap_d/2-0.8, snap_top-2.2], [snap_d/2-3, snap_top], [0, snap_top]]);
        translate([0, 0, -stem_z]) sphere(r=R+hat_gap, $fn=128);              // follows the ball
        // hollow inside: only a thin top and rim stay, which keeps the button light
        rotate_extrude() polygon([[0, neck_top-12], [snap_d/2-snap_wall, neck_top-12], [snap_d/2-snap_wall, snap_top-4.3],
                                  [snap_d/2-0.8-snap_wall, snap_top-2.6], [snap_d/2-3.5, snap_root], [0, snap_root]]);
        translate([0, 0, snap_top-0.4]) difference() {                        // accent ring on top
            cylinder(r=snap_d*0.31, h=1); translate([0, 0, -1]) cylinder(r=snap_d*0.31-1.2, h=3);
        }
    }
    cylinder(d=snap_stem_d, h=snap_root+0.01);                                // presses the switch
    for (a = [0, 120, 240]) rotate([0, 0, a]) {
        translate([lr-snap_leg_t, -snap_leg_w/2, snap_catch-snap_barb-2.6]) cube([snap_leg_t, snap_leg_w, snap_root-snap_catch+snap_barb+2.61]);
        rotate([90, 0, 0]) linear_extrude(snap_leg_w, center=true)            // 45 degree catch, gentle lead-in
            polygon([[lr-0.01, snap_catch], [lr+snap_barb, snap_catch-snap_barb], [lr-0.01, snap_catch-snap_barb-2.6]]);
        rotate([0, 0, 60-25]) rotate_extrude(angle=50)                        // guide rib, stays inside the hole
            translate([neck_d/2-1.2, seat_h+0.6]) square([1.2, snap_root-seat_h-0.59]);
    }
}

module button_placed() btn_frame() translate([0, 0, stem_z]) {
    if (button_style == "snap") snap_button(); else button();
    if (button_style == "dial") dial();
    if (button_style == "hat") translate([0, 0, neck_top+hat_gap]) hat();
}

// U-shaped clip: slides sideways into the button's groove and clicks over it
module clip() linear_extrude(clip_t) difference() {
    circle(d=flange_d);
    circle(d=groove_d+0.4);
    translate([0, -(groove_d-0.6)/2]) square([flange_d, groove_d-0.6]);
}

module clip_placed() if (button_style != "snap") btn_frame() translate([0, 0, stem_z+groove_z+0.05]) clip();

// ---------------- Things that must not collide ----------------
module board_keepout() board_frame() {
    translate([px0+glass_from_mic, py0, z_glass]) cube([glass_w, glass_h, glass_stack]);
    translate([pcb_cx, 0, z_pcb]) linear_extrude(pcb_t+back_parts) rr2d(pcb_w, pcb_h, pcb_r);
    // plugs sticking out past both long edges
    translate([px0+plug_top_u[0], -py0, z_pcb_back])
        cube([plug_top_u[1]-plug_top_u[0], plug_room, back_parts]);
    translate([px0+plug_bottom_u[0], py0-plug_room, z_pcb_back])
        cube([plug_bottom_u[1]-plug_bottom_u[0], plug_room, back_parts]);
    // USB-C plug
    translate([px1, py0+usb_v-6, z_pcb_back+usb_above_pcb-3.25]) cube([R+10-px1, 12, 6.5]);
}

module speaker_box() spk_frame() translate([-spk_h/2, -spk_w/2, spk_r-spk_t]) cube([spk_h, spk_w, spk_t]);

module switch_box() btn_frame() translate([-6, -6, sw_base]) cube([12, 12, sw_h]);

// A square block that fits the 12 x 12 mm switch pocket and holds a small
// switch on top, lifted so that its button ends up exactly where the big
// switch's button was: the printed button then presses it as designed. The
// four legs go out sideways along grooves on top, to solder the wires to.
module switch_adapter() {
  lift = sw_h - small_sw_h;                    // how much lower the small switch's top would be
  h = lift + small_sw_seat;                    // the adapter's height
  ow = sw_pocket_w - 0.4;                      // a little smaller than the pocket
  assert(lift > 0, "this switch is as tall as the 12 x 12 one or taller: no adapter needed");
  difference() {
    translate([-ow/2, -ow/2, 0]) cube([ow, ow, h]);
    translate([-(small_sw_w+0.3)/2, -(small_sw_w+0.3)/2, lift]) cube([small_sw_w+0.3, small_sw_w+0.3, small_sw_seat+1]);   // seat
    for (sx = [-1, 1], sy = [-1, 1])           // grooves for the legs, bent outwards
      translate([sx > 0 ? 0 : -ow, sy*2.25 - 0.6, h - 1]) cube([ow, 1.2, 2]);
  }
}

// ---------------- Output ----------------
if (part == "body") rotate([180, 0, 0]) body();
else if (part == "bezel") translate([0, 0, z_pcb]) rotate([180, 0, 0]) bezel();
else if (part == "lid") translate([0, 0, back_cut]) rotate([180, 0, 0]) lid();
else if (part == "button") {
    if (button_style == "snap") translate([0, 0, snap_top]) rotate([180, 0, 0]) snap_button();
    else translate([0, 0, btn_h]) rotate([180, 0, 0]) button();
}
else if (part == "dial") translate([0, 0, dial_top]) rotate([180, 0, 0]) dial();
else if (part == "button_set") {
    translate([0, 0, dial_top]) rotate([180, 0, 0]) dial();
    translate([40, 0, btn_h]) rotate([180, 0, 0]) button();
    translate([76, 0, 0]) clip();
}
else if (part == "all") {
    translate([-60, 60, 0]) rotate([180, 0, 0]) body();
    translate([60, 60, back_cut]) rotate([180, 0, 0]) lid();
    translate([-60, -55, z_pcb]) rotate([180, 0, 0]) bezel();
    if (button_style == "snap") translate([40, -40, snap_top]) rotate([180, 0, 0]) snap_button();
    else {
        translate([20, -40, dial_top]) rotate([180, 0, 0]) dial();
        translate([62, -40, btn_h]) rotate([180, 0, 0]) button();
        translate([100, -40, 0]) clip();
    }
}
else if (part == "hat") hat();
else if (part == "clip") clip();
else if (part == "switch_adapter") switch_adapter();
else if (part == "fit_test") translate([0, 0, -z_floor]) intersection() {
    bezel(hollow=false);
    // just the board's footprint + 4 mm, as thick as the glass pocket + the plate in front of it
    board_frame() translate([pcb_cx, 0, z_floor]) linear_extrude(z_pcb-z_floor+0.01)
        rr2d(pcb_w+8, pcb_h+8, pcb_r+4);
}
else if (part == "check") {
    intersection() { body(); lid(); }
    intersection() { body(); bezel(); }
    intersection() { bezel(); lid(); }
    intersection() {
        union() { body(); bezel(); lid(); }
        union() { board_keepout(); speaker_box(); switch_box(); button_placed(); clip_placed(); }
    }
    intersection() { board_keepout(); union() { speaker_box(); switch_box(); button_placed(); } }
    intersection() { speaker_box(); union() { switch_box(); button_placed(); } }
}
else rotate([tilt, 0, 0]) { // assembled preview, tilted as it stands on the table
    // render() builds each part as a real solid; the quick preview gets the
    // colours wrong with this many sphere cuts
    if (show_body)   color("DarkOrange") render() body();
    if (show_lid)    color("DarkOrange") render() lid();
    if (show_bezel)  color([0.12, 0.12, 0.12]) render() bezel();
    if (show_button) color(button_style == "hat" ? "Crimson" : "WhiteSmoke") render() { button_placed(); clip_placed(); }
    if (show_board) board_frame() {
        color("DarkGreen") translate([pcb_cx, 0, z_pcb]) linear_extrude(pcb_t) rr2d(pcb_w, pcb_h, pcb_r);
        color("Black") translate([px0+glass_from_mic, py0, z_glass]) cube([glass_w, glass_h, glass_stack]);
    }
}
