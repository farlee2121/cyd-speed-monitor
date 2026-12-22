include <lib/BOSL2/std.scad>
mm = 1.0; // I'm treating the units as millimeters
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish
$vpd = 250;
//$slop = 0.2;

radar_height = 70;
radar_width = 35;
radar_depth = 1;
radar_screw_inset = 1.6;
radar_screw_hole_diameter = 2;
radar_screw_mount_diameter = radar_screw_hole_diameter + 2;
// the longest screw I have 7mm, but if I make more than a prototype I'd probably get a shorter screw
radar_screw_depth = 7;
radar_screw_diameter = 2;

cyd_height = 86;
cyd_width = 50;
cyd_screw_inset = 3.5;
cyd_screen_depth = 4;
cyd_screen_height = 69.5;
cyd_screw_depth = 8;
cyd_screw_hole_diameter = 3;

usb_width = 20; // just going to leave both ports open. 18mm width for both. probably want a bit more margin
usb_height = 5; // I think usb-c is 4mm, but give it a bit of clearance
usb_inset_right = 9;
usb_inset_top = 6.5;

sd_width = 11; // probably want to give it a bit of margin
sd_height = 1;
sd_inset_from_usb_side = 32;


// Hmm this is the space I need to accomodate the pin connection, but I also need to account for the thickness of the case
case_depth = 35;
case_thickness = 4;
case_corner_radius = 2; //TODO
// the inner margin has to be fairly tight, at least on the sides with the USB and sd card
case_outer_width = cyd_width + case_thickness + 3;
case_outer_height = cyd_height + case_thickness + 3;
case_rounding = 3;

module radar_mount(){
    attachable(h = radar_screw_depth, d = radar_screw_mount_diameter){
        diff(){
            cylinder(h = radar_screw_depth, d = radar_screw_mount_diameter, center = true)
            attach(BOT, BOT, inside = true)
            // screw hole
            up(0.5) cylinder(h = radar_screw_depth, d = radar_screw_diameter-1, center = true);
        }
        children();
    }
}
module bottom(){
    dim = [case_outer_width, case_outer_height, case_thickness];

    attachable(dim){
        cuboid(dim, rounding = case_rounding, except = [TOP]){
            // LD2451 mounts
            for(x= [1,-1], y = [1,-1])
                attach(TOP,BOT, overlap = case_thickness/2)
                translate([x * (radar_width / 2 - radar_screw_inset), y * (radar_height / 2 - radar_screw_inset), 0])
                radar_mount();

        }
        children();
    }
}

module wall(){
    // NOTE: I'm forwarding attach points like it was a cube. I'm not sure how to set attach points like it was a tube and I don't need it anyway
    attachable(size = [case_outer_width, case_outer_height, case_depth]){
        // I think to get chamfer on the top inside edges i'll need to subtract a shape?
        rect_tube(h = case_depth, size = [case_outer_width, case_outer_height], wall = case_thickness, rounding = case_rounding, center = true);
        children();
    }
}

bottom() 
attach(TOP, BOT) wall();