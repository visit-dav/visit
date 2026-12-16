# ----------------------------------------------------------------------------
#  CLASSES: nightly
#
#  Test Case:  ordered_compositing.py
#
#  Tests:      Ordered compositing of transparent, single-domain geometry in
#              scalable parallel rendering, including RGBA pixel data.
#              Ensure .Z file only written when Depth requested.
#
#  Programmer: Kathleen Biagas  (codex assisted)
#  Date:       Fri Dec 11 2026
#
#  Modifications:
#
# ----------------------------------------------------------------------------

import os


def SaveRGBA(filename, withDepth=False):
    swa = GetSaveWindowAttributes()
    swa.outputToCurrentDirectory = 1
    swa.family = 0
    swa.fileName = filename
    swa.width = TestEnv.params["width"]
    swa.height = TestEnv.params["height"]
    swa.screenCapture = 0
    swa.format = swa.PNG
    # PixelData is a bit mask: RGB=1, Alpha=2, Luminance=4, Value=8, Depth=16
    if withDepth:
        swa.pixelData = 1 | 2 | 16
    else:
        swa.pixelData = 1 | 2
    SetSaveWindowAttributes(swa)
    SaveWindow()


def SetOrderedCompositingView():
    view = GetView3D()
    view.viewNormal = (0.259599, 0.378187, 0.888585)
    view.viewUp = (-0.201475, 0.921092, -0.333162)
    SetView3D(view)


rgbaName = "ordered_compositing_rgba"
depthName = rgbaName + ".depth.Z"
if os.path.exists(depthName):
    os.unlink(depthName)

# curv3d.silo has one domain. In a parallel engine only rank zero owns its
# geometry, so its per-rank bounds do not overlap and an order is available.
OpenDatabase(silo_data_path("curv3d.silo"))

ra = GetRenderingAttributes()
# orderComposite should be 'on' by default, but ensure it is for these tests
ra.orderComposite = 1
SetRenderingAttributes(ra)

AddPlot("Pseudocolor", "d")
pc = PseudocolorAttributes()
pc.opacityType = pc.Constant
pc.opacity = 0.4
SetPlotOptions(pc)
DrawPlots()
ResetView()
SetOrderedCompositingView()

# Normal RGB rendering checks for the historical white cast and missing
# fragments. A debug-5 engine log must report orderComposite=1 for this case.
Test("ordered_compositing_rgb")

# Exercise the same ordered path while requesting RGBA without depth.
SaveRGBA(rgbaName)
TestValueEQ("ordered_compositing_no_unrequested_depth",
            os.path.exists(depthName), False)

SaveRGBA(rgbaName, True)
TestValueEQ("ordered_compositing_with_depth",
            os.path.exists(depthName), True)

DeleteAllPlots()
CloseDatabase(silo_data_path("curv3d.silo"))

# Check the saved alpha channel directly.
OpenDatabase(rgbaName + ".png")
AddPlot("Pseudocolor", "alpha")
DrawPlots()
view = GetView2D()
view.viewportCoords = (0, 1, 0, 1)
SetView2D(view)
Test("ordered_compositing_rgba_alpha")
DeleteAllPlots()

Exit()
