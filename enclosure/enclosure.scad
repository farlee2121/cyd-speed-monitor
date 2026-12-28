include <lib/BOSL2/std.scad>
mm = 1.0; // I'm treating the units as millimeters
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish
$vpd = 300;
//$slop = 0.2;

radar_height = 70;
radar_width = 35;
radar_depth = 1;
radar_screw_inset = 1.6;
radar_screw_hole_diameter = 2;
radar_screw_mount_diameter = radar_screw_hole_diameter + 5;
// the longest screw I have 7mm, but if I make more than a prototype I'd probably get a shorter screw
radar_screw_depth = 6;
radar_screw_diameter = 2;
radar_screw_tap_diameter = 2;

cyd_height = 86;
cyd_width = 50;
cyd_screw_inset = 3.5;
cyd_screen_depth = 4;
cyd_screen_height = 69.5;
cyd_screw_depth = 8;
cyd_screw_diameter = 2;
cyd_screw_hole_diameter = 3;
cyd_inset_to_edge_of_screw_hole = 2.75;
cyd_board_depth = 1.6;

// Hmm this is the space I need to accomodate the pin connection, but I also need to account for the thickness of the case
case_depth = 35;
case_thickness = 2;
case_corner_radius = 2; //TODO
// the inner margin has to be fairly tight, at least on the sides with the USB and sd card
case_to_cyd_margin = 1;
case_inner_width = cyd_width + 2*case_to_cyd_margin;
case_inner_height = cyd_height + 2*case_to_cyd_margin;
case_outer_width = case_inner_width + 2*case_thickness;
case_outer_height = case_inner_height + 2*case_thickness;
case_rounding = 2;
cover_depth = 2;

cyd_mount_height = case_depth - cyd_board_depth - (1.5*cyd_screen_depth);
cyd_mount_screw_tap_diameter = 2.5;

usb_c_height = 3;
usb_slot_width = 22; // just going to leave both ports open. 18mm width for both. probably want a bit more margin
usb_slot_height = 6.5; // I think usb-c is 3mm, but give it a bit of clearance
usb_inset_from_cyd_right = 9.5;
usb_slot_inset_right = usb_inset_from_cyd_right + case_to_cyd_margin - 1.5;
usb_slot_inset_top = (case_depth - cyd_mount_height) + (usb_c_height/2);

sd_card_width = 11; // probably want to give it a bit of margin
sd_slot_width = sd_card_width + 3;
sd_slot_height = 2.5;
sd_inset_from_cyd_usb_side = 31.5; 
sd_slot_inset_from_usb_side = sd_inset_from_cyd_usb_side + case_to_cyd_margin - 1.5; 
sd_slot_inset_top = case_depth - cyd_mount_height;

cn1_width = 7;
cn1_notch_width = cn1_width + 2;
cn1_notch_height = 8 + (case_depth - cyd_mount_height);
cn1_notch_depth = case_thickness*(2/3);
cn1_notch_inset_from_top = 0;
cn1_inset_from_cyd_usb_side = 52;
cn1_notch_inset_from_usb_side = cn1_inset_from_cyd_usb_side + case_to_cyd_margin - 1;

module radar_mount(){
    attachable(h = radar_screw_depth, d = radar_screw_mount_diameter){
        diff(){
            cylinder(h = radar_screw_depth, d = radar_screw_mount_diameter, center = true)
            attach(BOT, BOT, inside = true, overlap = -0.5)
            // screw hole
            cylinder(h = radar_screw_depth, d = radar_screw_tap_diameter, center = true);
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

module cyd_mount(){
    margin_past_cyd_screw_hole = 1;
    thickness = cyd_inset_to_edge_of_screw_hole + cyd_screw_hole_diameter + margin_past_cyd_screw_hole + case_to_cyd_margin;
    // NOTE: our starting reference point is the corner matching with the case
    screw_hole_offset = thickness - (margin_past_cyd_screw_hole + 0.5*cyd_screw_hole_diameter + 0.5*cyd_mount_screw_tap_diameter); 
    dim = [thickness, thickness, cyd_mount_height];
    attachable(dim){
        difference(){
            // IMPORTANT: For unclear reasons the screw start disappears when the mount is attached to the wall when we're using attach() or the BOSL2 diff()
            //            If you change it to a different color instead of subtracting it, it was in the right spot, just not working as a difference. 
            //            But the bas difference() module is handling it fine
            cuboid(dim, rounding = thickness/2, edges = [FRONT+RIGHT], anchor = BACK+LEFT);
            // attach(TOP, TOP, inside = true, overlap = 0.2)
            translate([screw_hole_offset,-screw_hole_offset,cyd_mount_height/2 - cyd_screw_depth/2 + 0.2]) cylinder(h=cyd_screw_depth, d=cyd_mount_screw_tap_diameter, center = true);
        }
        children();
    }
}

module usb_slot(){
    epsilon = 0.2;
    inner = [usb_slot_width, usb_slot_height];
    outer = [usb_slot_width + 2, usb_slot_height + 3];
    total_depth = (case_thickness + 2*epsilon);
    level_depth = 0.25*total_depth;
    attachable(size = [each inner, total_depth], size2 = outer){
        prismoid(size1 = inner, size2 = outer, h = total_depth - level_depth, anchor = CENTER)
            // NOTE: a bit of overlap prevents little remaining bits after the
            //       aggregate shape is subtracted from the enclosure wall
            attach(BOT, TOP, overlap = 0.1)
            cuboid([each inner, level_depth + 0.1], anchor = TOP);
        children();
    }
}

module sd_slot(){
    inner = [sd_slot_width, sd_slot_height];
    outer = [sd_slot_width, sd_slot_height + 1.5*(case_depth - cyd_mount_height)];
    epsilon = 0.2;
    total_depth = (case_thickness + 2*epsilon);
    level_depth = 0.25*total_depth;
    attachable(size = [each inner, total_depth], size2 = outer){
        prismoid(size1 = inner, size2 = outer, h = total_depth - level_depth, anchor = CENTER)
            // NOTE: a bit of overlap prevents little remaining bits after the
            //       aggregate shape is subtracted from the enclosure wall
            attach(BOT, TOP, overlap = 0.1)
            cuboid([each inner, level_depth + 0.1], anchor = TOP);
        children();
    }
}

module cn1_notch(){
    dim = [cn1_notch_width, cn1_notch_depth, cn1_notch_height];
    attachable(dim){
        cuboid(dim);
        children();
    }
}

module wall(){
    // NOTE: I'm forwarding attach points like it was a cube. I'm not sure how to set attach points like it was a tube and I don't need it anyway
    attachable(size = [case_outer_width, case_outer_height, case_depth]){
        // I think to get chamfer on the top inside edges i'll need to subtract a shape?
        
        diff(){
            rect_tube(h = case_depth, isize = [case_inner_width, case_inner_height], wall = case_thickness, rounding = case_rounding, center = true){
                for(face1 = [FRONT,BACK], face2 = [LEFT, RIGHT]){
                    corner = face1+face2;
                    attach_part("inside")
                    // there's probably a way to make this happen with align, but I'm moving on
                    attach(corner,LEFT+BACK)
                    fwd((case_depth - cyd_mount_height)/2) 
                    cyd_mount();
                }
                attach_part("inside")
                attach(FRONT, BOT, align = [TOP+LEFT], inside = true, overlap = -0.1)
                    right(usb_slot_inset_right)
                    fwd(usb_slot_inset_top - (usb_slot_height / 2))
                    usb_slot();

                attach_part("inside")
                attach(LEFT, BOT, align = TOP+FRONT, inside = true, overlap = -0.1)
                    left(sd_slot_inset_from_usb_side)
                    fwd(sd_slot_inset_top)
                    sd_slot();

                attach_part("inside")
                    attach(LEFT, FRONT, align = TOP+FRONT, inside = true, overlap = (-cn1_notch_depth/2)+0.2)
                    left(cn1_notch_inset_from_usb_side + cn1_notch_width/2)
                    fwd(cn1_notch_inset_from_top + cn1_notch_height/2 - 0.2)
                    cn1_notch();
            }
        }

        children();
    }
}

bottom() 
attach(TOP, BOT) up(case_thickness/2) wall();