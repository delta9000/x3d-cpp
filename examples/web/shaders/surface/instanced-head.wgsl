// Items live in a storage buffer and the instance's slot arrives as a flat
// varying. All fragments of a triangle carry one slot, so derivatives after a
// branch on an item field stay within one item.
diagnostic(off, derivative_uniformity);
