// Copyright (c) Lawrence Livermore National Security, LLC and other VisIt
// Project developers.  See the top-level LICENSE file for dates and other
// details.  No copyright assignment is required to contribute to VisIt.

// *************************************************************************
//   avtVisItVTKRenderer.C
// *************************************************************************

#include <avtVisItVTKRenderer.h>

#include <avtParallel.h>

#include <DebugStream.h>
#include <TimingsManager.h>
#include <StackTimer.h>
#include <ImproperUseException.h>
#include <InvalidVariableException.h>
#include <avtCallback.h>
#include <avtGhostData.h>

#include <vtkImageData.h>
#include <vtkCellData.h>
#include <vtkPointData.h>
#include <vtkDataArray.h>
#include <vtkFloatArray.h>
#include <vtkDataObject.h>
#include <vtkRectilinearGrid.h>
#include <vtkRenderer.h>
#include <vtkVolume.h>
#include <vtkVolumeProperty.h>
#include <vtkGPUVolumeRayCastMapper.h>
#include <vtkSmartVolumeMapper.h>
#include <vtkColorTransferFunction.h>
#include <vtkPiecewiseFunction.h>

#include <visit-config.h> // for HAVE_OSPRAY

#ifdef HAVE_OSPRAY
    #include <vtkOSPRayVolumeMapper.h>
    #include <vtkOSPRayRendererNode.h>
#endif

#ifdef HAVE_ANARI
    #include <sstream>
    #include <vtkAnariPass.h>
    #include <vtkAnariVolumeMapper.h>
#endif

#include <string>
#include <vector>

// #define DUMP_IMAGE_DATA

#ifdef DUMP_IMAGE_DATA
    #include <vtkXMLImageDataWriter.h>
#endif

// #ifdef PARALLEL
//   #define LOCAL_DEBUG std::cerr << __LINE__ << " [VisItVTKRenderer] " \
//                                 << "rank: "  << PAR_Rank() << "  "
// #else
//   #define LOCAL_DEBUG std::cerr << __LINE__ << " [VisItVTKRenderer] "
// #endif

#define LOCAL_DEBUG debug5 << " [VisItVTKRenderer] "

// ****************************************************************************
//  Method: avtVisItVTKRenderer constructor
//
//  Programmer: Allen R. Sanderson
//  Creation:  30 November 2021
//
//  Modifications:
//
// ****************************************************************************

avtVisItVTKRenderer::avtVisItVTKRenderer()
{
    LOCAL_DEBUG << "Creating a new renderer." << std::endl;

    m_transFunc      = vtkColorTransferFunction::New();
    m_opacity        = vtkPiecewiseFunction::New();
    m_volumeProperty = vtkVolumeProperty::New();
    m_volume         = vtkVolume::New();
}

// ****************************************************************************
//  Method: avtVisItVTKRenderer destructor
//
//  Programmer: Allen R. Sanderson
//  Creation:  30 November 2021
//
//  Modifications:
//
// ****************************************************************************

avtVisItVTKRenderer::~avtVisItVTKRenderer()
{
    if (m_volume != nullptr)
    {
        m_volume->Delete();
    }
    if (m_volumeMapper != nullptr)
    {
        m_volumeMapper->Delete();
    }
    if (m_volumeProperty != nullptr)
    {
        m_volumeProperty->Delete();
    }

    if (m_imageToRender != nullptr)
    {
        m_imageToRender->Delete();
    }

    if (m_opacity != nullptr)
    {
        m_opacity->Delete();
    }
    if (m_transFunc != nullptr)
    {
        m_transFunc->Delete();
    }
}


// ****************************************************************************
//  Method:  avtVisItVTKRenderer::SetAtts
//
//  Purpose:
//    Set the attributes
//
//  Arguments:
//    a       : the new attributes
//
//  Programmer: Allen R. Sanderson
//  Creation:  30 November 2021
//
//  Modifications:
//
// ****************************************************************************

void
avtVisItVTKRenderer::SetAtts(const AttributeGroup *a)
{
    const VolumeAttributes *newAtts = (const VolumeAttributes*)a;

    if (*newAtts == m_atts)
        return;

    m_atts = *(const VolumeAttributes*) a;
}

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::NumberOfComponents
//
//  Purpose:
//    Set the number of components based on the color and
//    opacity variable names.
//
//  Arguments:
//    activeVariable  : the active variable
//    opacityVariable : the opacity variable
//
//  Programmer: Allen R. Sanderson
//  Creation:  30 November 2021
//
//  Modifications:
//
// ****************************************************************************

int
avtVisItVTKRenderer::NumberOfComponents(const std::string activeVariable,
                                        const std::string opacityVariable)
{
    if( opacityVariable == activeVariable )
    {
        avtCallback::IssueWarning("The opacity variable is the same as "
                                  "the primary variable. Ignoring it and "
                                  "any possible min/max setting.");

        m_nComponents = 1;
    }
    else if( opacityVariable != "default" )
    {
        m_nComponents = 2;

#ifdef HAVE_OSPRAY
        if( m_atts.GetOSPRayEnabledFlag() )
        {
            avtCallback::IssueWarning("The opacity variable is not the same as "
                                      "the primary variable."
                                      "Two component rendering is not "
                                      "available with OSPRay. Ignoring it and "
                                      "any possible min/max setting.");
            m_nComponents = 1;
            m_opacityVarName = "default";
        }
#endif
    }
    else
    {
        m_nComponents = 1;
    }

    LOCAL_DEBUG << "nComponents: " << m_nComponents << "  "
                << std::endl;

    return m_nComponents;
}

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::NeedImage
//
//  Purpose:
//    Checks the color min/max and if needed the opacity min/max to
//    determine if an image is needed.
//
//    NOTE: m_nComponents must be set before being called.
//
//  Arguments:
//    none
//
//  Programmer: Allen R. Sanderson
//  Creation:  30 November 2021
//
//  Modifications:
//    Kathleen Biagas, Tue Feb 6 2024
//    Check if current input matches previous (only doing pointer comparison).
//    This will allow multi-domain problems that were not resampled to still
//    have all their domains rendered (as long as they are rect grids).
//
// ****************************************************************************

bool
avtVisItVTKRenderer::NeedImage(vtkDataSet *input)
{
    // if the input is different than previous we are probably
    // dealing with a multi-domain that wasn't resampled.
    // Set m_firstPass to true so m_needImage will be re-evaluated
    // and the new dataset/domain can be rendered.
    if(input != previousInput)
    {
        m_firstPass = true;
        previousInput = input;
    }

    if( m_firstPass == true ||

        // Color variable change or min/max change. The active var
        // name triggers needing an image on the first pass.
        m_useColorVarMin != m_atts.GetUseColorVarMin() ||
        (m_atts.GetUseColorVarMin() &&
         m_colorVarMin != m_atts.GetColorVarMin()) ||
        m_useColorVarMax != m_atts.GetUseColorVarMax() ||
        (m_atts.GetUseColorVarMax() &&
         m_colorVarMax != m_atts.GetColorVarMax()) ||

        // Opacity variable change or min/max change.
        (m_nComponents == 2 &&
         (m_opacityVarName != m_atts.GetOpacityVariable() ||
          m_useOpacityVarMin != m_atts.GetUseOpacityVarMin() ||
          (m_atts.GetUseOpacityVarMin() &&
           m_opacityVarMin != m_atts.GetOpacityVarMin()) ||
          m_useOpacityVarMax != m_atts.GetUseOpacityVarMax() ||
          (m_atts.GetUseOpacityVarMax() &&
           m_opacityVarMax != m_atts.GetOpacityVarMax()))) )
    {
        if( m_nComponents == 0 )
        {
            EXCEPTION1(ImproperUseException,
                       "NeedImage is being called without the number of components being set. This error is a developer error");
        }

        m_firstPass = false;

        // Store the color variable values so to check for a state change.
        m_useColorVarMin = m_atts.GetUseColorVarMin();
        m_colorVarMin    = m_atts.GetColorVarMin();
        m_useColorVarMax = m_atts.GetUseColorVarMax();
        m_colorVarMax    = m_atts.GetColorVarMax();

        // Store the opacity variable values so to check for a state change.
        if( m_nComponents == 2 )
        {
            m_opacityVarName   = m_atts.GetOpacityVariable();
            m_useOpacityVarMin = m_atts.GetUseOpacityVarMin();
            m_opacityVarMin    = m_atts.GetOpacityVarMin();
            m_useOpacityVarMax = m_atts.GetUseOpacityVarMax();
            m_opacityVarMax    = m_atts.GetOpacityVarMax();
        }

        m_needImage = true;
    }
    else
    {
        m_needImage = false;
    }

    LOCAL_DEBUG << "needImage: " << m_needImage << "  "
                << std::endl;

    return m_needImage;
}

// ****************************************************************************
//  Method: avtVisItVTKRenderer::IsGhostRegion
//
//  Purpose:
//    Returns true if the region contains all ghost zones.
//
//  Programmer: Eric Brugger
//  Creation:   Fri Dec  4 11:53:26 PST 2026
//
//  Modifications:
//
// ****************************************************************************

bool
avtVisItVTKRenderer::IsGhostRegion(vtkDataArray *ghostZoneArr,
    int nx, int nxy, int ix1, int ix2, int iy1, int iy2, int iz1, int iz2)
{
    for (int z = iz1; z < iz2; ++z)
    {
         for (int y = iy1; y < iy2; ++y)
         {
             for (int x = ix1; x < ix2; ++x)
             {
                 int id = z * nxy + y * nx + x;
                 if (!avtGhostData::IsGhostZone(ghostZoneArr->GetTuple1(id)))
                 {
                     return false;
                 }
             }
         }
    }

    return true;
}

// ****************************************************************************
//  Method: avtVisItVTKRenderer::UpdateRenderingState
//
//  Purpose:
//    Updates the VTK Rendering.
//
//    NOTE: NeedImage must be called at least once before being called.
//
//  Programmer: Allen R. Sanderson
//  Creation:   30 November 2021
//
//  Modifications:
//    Eric Brugger, Fri Dec  4 11:53:26 PST 2026
//    Add logic to determine if there are ghost zones and then remove them
//    when transfering the data to the image.
//
// ****************************************************************************

#ifndef NO_DATA_VALUE
  #define NO_DATA_VALUE -1e+37
#endif

void
avtVisItVTKRenderer::UpdateRenderingState(vtkDataSet * in_ds,
                                          vtkRenderer *renderer)
{
    StackTimer t0("VisItVTKRenderer Rendering");

#ifndef HAVE_OSPRAY
    if( m_atts.GetOSPRayEnabledFlag() )
    {
        avtCallback::IssueWarning("Trying to use OSPRay when VTK was not built with OSPRay support. The default VTK renderering will be used.");
    }
#endif

    if( in_ds->GetDataObjectType() != VTK_RECTILINEAR_GRID )
    {
        LOCAL_DEBUG << "Only a vtkRectilinearGrid can be rendered."
                    << std::endl;

        EXCEPTION1(ImproperUseException,
                   "Only a vtkRectilinearGrid can be rendered. This exception can be fixed by resampling the data on to a rectilinear mesh");
    }

    // Create a new image if needed.
    if( m_imageToRender == nullptr || m_needImage  )
    {
        if( m_firstPass == true )
        {
            EXCEPTION1(ImproperUseException,
                       "UpdateRenderingState is being called before NeedImage has been called. This error is a developer error");
        }

        if((m_dataRange[0] > m_dataRange[1]) ||
           (m_nComponents == 2 && m_opacityRange[0] > m_opacityRange[1]))
        {
            EXCEPTION1(ImproperUseException,
                       "UpdateRenderingState is being called before the data ranges have been set. This error is a developer error");
        }

        LOCAL_DEBUG << "Converting from rectilinear grid to image data."
                    << std::endl;

        // Now to the business
        vtkRectilinearGrid* rgrid = vtkRectilinearGrid::SafeDownCast( in_ds );

        // Get the bounds and extents.
        double bounds[6];
        rgrid->GetBounds(bounds);

        int dims[3], extent[6];
        rgrid->GetDimensions(dims);
        rgrid->GetExtent(extent);

        // Get the spacing from the input grid.
        double spacingX = (rgrid->GetXCoordinates()->GetTuple1(1)-
                           rgrid->GetXCoordinates()->GetTuple1(0));
        double spacingY = (rgrid->GetYCoordinates()->GetTuple1(1)-
                           rgrid->GetYCoordinates()->GetTuple1(0));
        double spacingZ = (rgrid->GetZCoordinates()->GetTuple1(1)-
                           rgrid->GetZCoordinates()->GetTuple1(0));

        // Get the active variable scalar data array.
        vtkDataArray *dataArr = in_ds->GetPointData()->GetScalars();

        if( dataArr )
        {
            m_cellData = false;
        }
        else
        {
            dataArr = in_ds->GetCellData()->GetScalars();

            if( dataArr == nullptr )
            {
                EXCEPTION1(InvalidVariableException, "");
            }

            m_cellData = true;
        }

        // There could be a ghost cell data array.
        vtkDataArray *ghostZoneArr = in_ds->GetCellData()->GetScalars("avtGhostZones");

        // There could be a separate opacity scalar data array.
        vtkDataArray *opacityArr = nullptr;

        if( m_nComponents == 2 )
        {
            std::string opacityVarName = m_atts.GetOpacityVariable();

            opacityArr = in_ds->GetPointData()->GetScalars( opacityVarName.c_str() );
            if( m_cellData && opacityArr )
            {
                EXCEPTION1(ImproperUseException, "The opacity data centering (point) does not match the primary data centering (cell). This exception can be fixed by resampling the data on to a common rectilinear mesh");
            }

            if( opacityArr == nullptr )
            {
              opacityArr = in_ds->GetCellData()->GetScalars( opacityVarName.c_str() );

                if( !m_cellData && opacityArr )
                {
                    EXCEPTION1(ImproperUseException, "The opacity data centering (cell) does not match the primary data centering (point). This exception can be fixed by resampling the data on to a common rectilinear mesh");
                }

                if( opacityArr == nullptr )
                {
                    EXCEPTION1(InvalidVariableException, opacityVarName);
                }
            }
        }

        // Might be useful - not sure yet???
        // vtkDataArray *gradientArr = nullptr;
        // if( gradientVarName != "default" )
        //   gradientArr = in_ds->GetPointData()->GetVectors( gradientVarName.c_str() );

        // If needed adjust the color var range
        if( m_atts.GetUseColorVarMin() )
            m_dataRange[0] = m_atts.GetColorVarMin();
        if( m_atts.GetUseColorVarMax() )
            m_dataRange[1] = m_atts.GetColorVarMax();

        // If needed adjust the opacity var range
        if( m_nComponents == 2 )
        {
            if( m_atts.GetUseOpacityVarMin() )
                m_opacityRange[0] = m_atts.GetOpacityVarMin();
            if( m_atts.GetUseOpacityVarMax() )
                m_opacityRange[1] = m_atts.GetOpacityVarMax();
        }

        LOCAL_DEBUG << "dims : "
                    << dims[0] << "  " << dims[1] << "  " << dims[2] << "  "
                    << std::endl;

        LOCAL_DEBUG << "extent : "
                    << extent[0] << "  " << extent[1] << "  "
                    << extent[2] << "  " << extent[3] << "  "
                    << extent[4] << "  " << extent[5] << "  "
                    << std::endl;

        LOCAL_DEBUG << "bounds : "
                    << bounds[0] << "  " << bounds[1] << "  "
                    << bounds[2] << "  " << bounds[3] << "  "
                    << bounds[4] << "  " << bounds[5] << "  "
                    << std::endl;

        LOCAL_DEBUG << "spacing : "
                    << spacingX << "  " << spacingY << "  " << spacingZ << "  "
                    << std::endl;

        LOCAL_DEBUG << "data range : "
                    << m_dataRange[0] << "  " << m_dataRange[1] << "  "
                    << std::endl;

        if( m_nComponents == 2 )
            LOCAL_DEBUG << "opacity range : "
                        << m_opacityRange[0] << "  " << m_opacityRange[1] << "  "
                        << std::endl;

        LOCAL_DEBUG << "expecting "
                    << (m_cellData ? "cell " : "point ") << "data "
                    << std::endl;

        // Determine if there are ghost zones that need to be stripped out.
        int ix1 = 0, ix2 = dims[0] - m_cellData;
        int iy1 = 0, iy2 = dims[1] - m_cellData;
        int iz1 = 0, iz2 = dims[2] - m_cellData;
        if (ghostZoneArr)
        {
            int nx = dims[0]-1;
            int ny = dims[1]-1;
            int nz = dims[2]-1;
            int nxy = nx*ny;

            if (IsGhostRegion(ghostZoneArr, nx, nxy, 0, 1, 0, ny, 0, nz))
                ix1 += 1;
            if (IsGhostRegion(ghostZoneArr, nx, nxy, nx-1, nx, 0, ny, 0, nz))
                ix2 -= 1;
            if (IsGhostRegion(ghostZoneArr, nx, nxy, 0, nx, 0, 1, 0, nz))
                iy1 += 1;
            if (IsGhostRegion(ghostZoneArr, nx, nxy, 0, nx, ny-1, ny, 0, nz))
                iy2 -= 1;
            if (IsGhostRegion(ghostZoneArr, nx, nxy, 0, nx, 0, ny, 0, 1))
                iz1 += 1;
            if (IsGhostRegion(ghostZoneArr, nx, nxy, 0, nx, 0, ny, nz-1, nz))
                iz2 -= 1;
        }

        // Determine the image size when the ghost zones are removed.
        int imgDims[3], imgExtent[3];
        imgDims[0] = ix2 - ix1 + m_cellData;
        imgDims[1] = iy2 - iy1 + m_cellData;
        imgDims[2] = iz2 - iz1 + m_cellData;
        imgExtent[0] = 0; imgExtent[1] = imgDims[0] - 1;
        imgExtent[2] = 0; imgExtent[3] = imgDims[1] - 1;
        imgExtent[4] = 0; imgExtent[5] = imgDims[2] - 1;

        double imgBounds[6];
        imgBounds[0] = bounds[0] + ix1 * spacingX;
        imgBounds[1] = bounds[1] - ((dims[0] - m_cellData) - ix2) * spacingX;
        imgBounds[2] = bounds[2] + iy1 * spacingY;
        imgBounds[3] = bounds[3] - ((dims[1] - m_cellData) - iy2) * spacingY;
        imgBounds[4] = bounds[4] + iz1 * spacingZ;
        imgBounds[5] = bounds[5] - ((dims[2] - m_cellData) - iz2) * spacingZ;

        LOCAL_DEBUG << "realExtent : "
                    << ix1 << "  " << ix2 << "  "
                    << iy1 << "  " << iy2 << "  "
                    << iz1 << "  " << iz2 << "  "
                    << std::endl;

        LOCAL_DEBUG << "imgDims: "
                    << imgDims[0] << "  " << imgDims[1] << "  "
                    << imgDims[2] << "  "
                    << std::endl;

        LOCAL_DEBUG << "imgExtent : "
                    << imgExtent[0] << "  " << imgExtent[1] << "  "
                    << imgExtent[2] << "  " << imgExtent[3] << "  "
                    << imgExtent[4] << "  " << imgExtent[5] << "  "
                    << std::endl;

        LOCAL_DEBUG << "imgBounds : "
                    << imgBounds[0] << "  " << imgBounds[1] << "  "
                    << imgBounds[2] << "  " << imgBounds[3] << "  "
                    << imgBounds[4] << "  " << imgBounds[5] << "  "
                    << std::endl;

        // The volume mapper requires a vtkImageData as input.
        if( m_imageToRender != nullptr )
            m_imageToRender->Delete();

        m_imageToRender = vtkImageData::New();
        m_imageToRender->SetDimensions(imgDims);
        m_imageToRender->SetExtent(imgExtent);
        m_imageToRender->SetSpacing(spacingX, spacingY, spacingZ);
        m_imageToRender->SetOrigin(imgBounds[0], imgBounds[2], imgBounds[4]);

        // The color and opacity data may be separate components which
        // requires the IndependentComponents in the
        // vtkVolumeProperties set to 'off'

        // Data size for the image data as either point or cell data.
        vtkIdType dataSize =
            (imgDims[0]-m_cellData) * (imgDims[1]-m_cellData) * (imgDims[2]-m_cellData);

        // Allocate the new scalars
        vtkDataArray* scalars = vtkDataArray::CreateDataArray(VTK_FLOAT);
        scalars->SetName("ImageScalars");
        scalars->SetNumberOfComponents(m_nComponents);
        scalars->SetNumberOfTuples(dataSize);

        if( m_cellData )
            m_imageToRender->GetCellData()->SetScalars(scalars);
        else
            m_imageToRender->GetPointData()->SetScalars(scalars);

        scalars->Delete();

        // The values on the image must be scaled to between 0 and 255.
        double dataScale    = 255.0f / (   m_dataRange[1] -    m_dataRange[0]);
        double opacityScale = 255.0f / (m_opacityRange[1] - m_opacityRange[0]);

        if( m_dataRange[1] <= m_dataRange[0])
            dataScale = 0;

        if( m_opacityRange[1] <= m_opacityRange[0])
            opacityScale = 0;

        // Transfer the rectilinear grid data to the image data and
        // scale to the proper range. Ghost zones are eliminated during
        // the transfer.
        m_useInterpolation = true;

        // VisIt populates empty space with the NO_DATA_VALUE.
        // This needs to map this to a value that the mapper accepts,
        // and then clamp it so to be fully translucent.
        int imgId = 0;
        int nx = dims[0] - m_cellData;
        int ny = dims[1] - m_cellData;
        int nz = dims[2] - m_cellData;
        int nxy = nx*ny;
        for (int z = iz1; z < iz2; ++z)
        {
            for (int y = iy1; y < iy2; ++y)
            {
                for (int x = ix1; x < ix2; ++x)
                {
                    int ptId = z * nxy + y * nx + x;
                    // The color and opacity data may differ so add
                    // both as two separate components.
                    double dataTuple = dataArr->GetTuple1(ptId);
                    if (dataTuple <= NO_DATA_VALUE)
                    {
                        // The color map is 0 -> 255. For no data values,
                        // assign a new value just out side of the map.
                        scalars->SetComponent(imgId, 0, -1.0);
                        m_useInterpolation = false;
                    }
                    else
                    {
                        double val = (dataTuple - m_dataRange[0]) * dataScale;

                        if( val < 0   ) val = 0;
                        if( val > 255 ) val = 255;

                        scalars->SetComponent(imgId, 0, val);
                    }

                    if( m_nComponents == 2 )
                    {
                        double opacityTuple = opacityArr->GetTuple1(ptId);
                        if (opacityTuple <= NO_DATA_VALUE)
                        {
                            // The opacity map is 0 -> 255. For no data values,
                            // assign a new value just out side of the map.
                            scalars->SetComponent(imgId, 1, -1.0);
                            m_useInterpolation = false;
                        }
                        else
                        {
                            double val = (opacityTuple - m_opacityRange[0]) * opacityScale;
                            if( val < 0   ) val = 0;
                            if( val > 255 ) val = 255;

                            scalars->SetComponent(imgId, 1, val);
                        }
                    }

                    // double gradientTuple = gradientArr->GetTuple1(ptId);
                    // if (gradientTuple <= NO_DATA_VALUE)
                    // {
                    //     // The gradient map is 0 -> 255. For no data values,
                    //     // assign a new value just out side of the map.
                    //     scalars->SetComponent(imgId, 2, -1.0);
                    //     m_useInterpolation = false;
                    // }
                    // else
                    // {
                    //     scalars->SetComponent(imgId, 2, val);
                    // }

                    imgId++;
                }
            }
        }

        LOCAL_DEBUG << "useInterpolation: "
                    << m_useInterpolation << "  "
                    << std::endl;

        // LOCAL_DEBUG << "NumberOfTuples: "
        //             << dataArr->GetNumberOfTuples() << "  "
        //             << " NumberOfTuples: "
        //             << ptId
        //             << std::endl;

#ifdef DUMP_IMAGE_DATA
        // For debugging the data images.
        {
            std::stringstream name;
            name << "vp_data_image_" << m_nComponents << "_comps";

#ifdef PARALLEL
            if( PAR_Size() > 1 )
              name << "_rank_" << PAR_Rank();
#endif

            name << ".vti";

            vtkXMLImageDataWriter* writer = vtkXMLImageDataWriter::New();
            writer->SetInputData(m_imageToRender);
            writer->SetFileName(name.str().c_str());
            writer->Write();
            writer->Delete();
        }
#endif
    }

    // Create a new volume mapper if needed.
    if(m_OSPRayEnabled != m_atts.GetOSPRayEnabledFlag())
    {
        m_OSPRayEnabled = m_atts.GetOSPRayEnabledFlag();

        if (m_volumeMapper != nullptr)
            m_volumeMapper->Delete();

        // Create the volume mapper.
#ifdef HAVE_OSPRAY
        if( m_atts.GetOSPRayEnabledFlag() )
        {
            m_volumeMapper = vtkOSPRayVolumeMapper::New();

            LOCAL_DEBUG << "OSPRay Volume Mapper "
                        << std::endl;
        }
#endif
    }
#ifdef HAVE_ANARI
    else if(m_atts.GetRendererType() == VolumeAttributes::ANARI)
    {
        bool anariLibraryInitialized = true;
        auto anariAttributes = m_atts.GetAnariAttributes();

        std::string previousAnariLibrary = m_anariLibrary;
        m_anariLibrary = anariAttributes.GetAnariLibrary();

        std::string previousAnariLibrarySubtype = m_anariLibrarySubtype;
        m_anariLibrarySubtype = anariAttributes.GetAnariLibrarySubtype();

        if(previousAnariLibrary != m_anariLibrary || previousAnariLibrarySubtype != m_anariLibrarySubtype)
        {
            anariLibraryInitialized = false;
            
            if(m_volumeMapper != nullptr)
            {
                m_volumeMapper->Delete();
                m_volumeMapper = nullptr;
            }
        }

        // Only the engine (see NetworkManager_CreateVisWindow) enables real
        // ANARI device creation; on the viewer/GUI, fall through to the
        // generic GPU mapper fallback below instead of creating a device
        // that may not have any backend libraries available locally.
        if(anariAttributes.GetAnariRendering() && avtCallback::GetAnariDeviceCreationEnabled())
        {
            LOCAL_DEBUG << "ANARI Volume Mapper " << std::endl;
            vtkAnariVolumeMapper *anariVolumeMapper = nullptr;

            if(m_volumeMapper != nullptr &&
               m_volumeMapper->IsA("vtkAnariVolumeMapper"))
            {
                debug5 << "Reusing existing ANARI Volume Mapper " << std::endl;
                anariVolumeMapper = vtkAnariVolumeMapper::SafeDownCast(m_volumeMapper);
            }
            else
            {
                if(m_volumeMapper != nullptr)
                {
                    m_volumeMapper->Delete();
                }

                debug5 << "Creating new ANARI Volume Mapper " << std::endl;
                anariVolumeMapper = vtkAnariVolumeMapper::New();
                m_volumeMapper = anariVolumeMapper;
            }
            
            if(!anariVolumeMapper->GetInitialized())
            {
                anariVolumeMapper->Init();
            }

            auto* anariPass = anariVolumeMapper->GetAnariPass();

            if(!anariLibraryInitialized)
            {
                anariLibraryInitialized = SetAnariLibrary(anariPass);
            }

            if(anariLibraryInitialized)
            {
                std::string previousAnariRendererSubtype = m_anariRendererSubtype;
                m_anariRendererSubtype = anariAttributes.GetAnariRendererSubtype();

                if(previousAnariRendererSubtype != m_anariRendererSubtype)
                {
                    SetAnariRendererSubtype(anariPass);
                }

                if(!anariAttributes.GetUsingUsdDevice())
                {
                    SetAnariRendererParameters(anariPass);
                }
                else
                {
                    SetAnariUSDParameters(anariPass);
                }
            }
            else
            {
                debug5 << "[ANARI::Volume] Failed to set ANARI library" << std::endl;
                anariVolumeMapper->Delete();
                m_volumeMapper = nullptr;
            }
        }
    }
#endif

    // When using Serial (GPU) renderer, ensure we have the GPU mapper;
    // switching from OSPRay or ANARI leaves the wrong mapper otherwise.
    if (!m_atts.GetOSPRayEnabledFlag() &&
        m_atts.GetRendererType() != VolumeAttributes::ANARI)
    {
        if (m_volumeMapper != nullptr &&
            !m_volumeMapper->IsA("vtkGPUVolumeRayCastMapper"))
        {
            m_volumeMapper->Delete();
            m_volumeMapper = nullptr;
        }
    }

    if( m_volumeMapper == nullptr )
    {
        m_volumeMapper = vtkGPUVolumeRayCastMapper::New();
            LOCAL_DEBUG << "GPU Volume Ray Cast Mapper "
                        << std::endl;
        m_volumeMapper->SetBlendModeToComposite();
    }

    if( m_cellData )
        m_volumeMapper->SetScalarModeToUseCellData();
    else
        m_volumeMapper->SetScalarModeToUsePointData();

    m_volumeMapper->SetInputData(m_imageToRender);

    constexpr double rgbaScale = 1.0 / 255.0;

    // Create the transfer function and the opacity mapping.
    constexpr int tableSize = 256;
    unsigned char rgba[tableSize*4];
    m_atts.GetTransferFunction(rgba);

    // To make the NO_DATA_VALUEs fully translucent turn clamping
    // off (opacity becomes 0.0)
    m_transFunc->RemoveAllPoints();
    m_transFunc->SetScaleToLinear();
    m_transFunc->SetClamping(false);

    m_opacity->RemoveAllPoints();
    m_opacity->SetClamping(false);

    double atten = m_atts.GetOpacityAttenuation();

    // Add the color map to vtk's transfer function
    for(int i = 0; i < tableSize; i++)
    {
        int rgbIdx  = 4 * i;
        m_transFunc->AddRGBPoint(i,
                                 double(rgba[rgbIdx    ]) * rgbaScale,
                                 double(rgba[rgbIdx + 1]) * rgbaScale,
                                 double(rgba[rgbIdx + 2]) * rgbaScale);
        m_opacity->AddPoint(i, double(rgba[rgbIdx + 3]) * rgbaScale * atten);
    }

    // For some reason, the endpoints aren't included when
    // clamping is turned off. So add some padding on the ends of
    // the mapping functions. Making the opacity fully transparent
    // since the logic that eliminates empty space when resampling
    // depends on the transfer function being fully transparent at
    // the bottom of the transfer function. This doesn't fully solve
    // the issue but it helps.
    m_transFunc->AddRGBPoint(-1,
                             double(rgba[0]) * rgbaScale,
                             double(rgba[1]) * rgbaScale,
                             double(rgba[2]) * rgbaScale);
    m_opacity->AddPoint(-1, 0.);

    int rgbIdx = (tableSize-1) * 4;
    m_transFunc->AddRGBPoint(tableSize,
                             double(rgba[rgbIdx    ]) * rgbaScale,
                             double(rgba[rgbIdx + 1]) * rgbaScale,
                             double(rgba[rgbIdx + 2]) * rgbaScale);
    m_opacity->AddPoint(tableSize, double(rgba[rgbIdx + 3]) * rgbaScale * atten);

    // Set the volume properties.
    m_volumeProperty->SetColor(m_transFunc);
    m_volumeProperty->SetScalarOpacity(m_opacity);
    // volumeProperty->SetGradientOpacity(gradient);
    m_volumeProperty->SetIndependentComponents( m_nComponents == 1 );
    m_volumeProperty->SetShade( m_atts.GetLightingFlag() );

    LOCAL_DEBUG << "HasGradientOpacity: "
                << m_volumeProperty->HasGradientOpacity() << "  "
                << std::endl;

    // Set ambient, diffuse, specular, and specular power (shininess).
    const double *matProp = m_atts.GetMaterialProperties();

    if (m_atts.GetLightingFlag() && matProp != nullptr)
    {
        LOCAL_DEBUG << "lightingEnabled: " << m_atts.GetLightingFlag() << "  "
                    << matProp[0] << "  "
                    << matProp[1] << "  "
                    << matProp[2] << "  "
                    << matProp[3] << "  "
                    << std::endl;

        m_volumeProperty->SetAmbient(matProp[0]);
        m_volumeProperty->SetDiffuse(matProp[1]);
        m_volumeProperty->SetSpecular(matProp[2]);
        m_volumeProperty->SetSpecularPower(matProp[3]);
    }

    // If the dataset contains NO_DATA_VALUEs, interpolation will
    // not work correctly on the boundaries (between a real value
    // and a no data value). Hopefully this will be addressed in the
    // future. For now, only interpolate when the dataset contains
    // none of these values.
    if (m_useInterpolation)
    {
        m_volumeProperty->SetInterpolationTypeToLinear();
    }
    else
    {
        m_volumeProperty->SetInterpolationTypeToNearest();
    }

    // A sample distance needs to be calculate the so to apply an
    // opacity correction.
    //
    // NOTE 1: vtkSmartVolumeMapper->SetSampleDistance does not work, so we
    // need to rely on vtkVolumeProperty->SetScalarOpacityUnitDistance.
    //
    // NOTE 2: This magic number "sampleDistReference" is completely
    // made up. It acts as a "reference sample count" that results in
    // an opacity correction that generally "looks good". Increasing this
    // value will result in an increased opacity intensity, while decreasing
    // this value will result in a decreased opacity intensity.
    double spacing[3];
    m_imageToRender->GetSpacing(spacing);

    double sampleDistReference = 1.0 / 10.0;
    double averageSpacing = (spacing[0] + spacing[1] + spacing[2]) / 3.0;
    double sampleDist     = averageSpacing / sampleDistReference;

    m_volumeProperty->SetScalarOpacityUnitDistance(1, sampleDist);

    LOCAL_DEBUG << "sampleDist: " << sampleDist << "  "
                << std::endl;

    // Set up the volume
    m_volume->SetMapper(m_volumeMapper);
    m_volume->SetProperty(m_volumeProperty);

#ifdef HAVE_OSPRAY
    if( m_atts.GetOSPRayEnabledFlag() )
    {
        LOCAL_DEBUG << "RenderType: "
                    << (m_atts.GetOSPRayRenderType() ? "PathTracer" : "SciVis") << "  "
                    << std::endl;

        if( m_atts.GetOSPRayRenderType() == 1 )
            vtkOSPRayRendererNode::SetRendererType("pathtracer", renderer);
        else
            vtkOSPRayRendererNode::SetRendererType("scivis", renderer);

        vtkOSPRayRendererNode::SetSamplesPerPixel(m_atts.GetOSPRaySPP(), renderer);
        vtkOSPRayRendererNode::SetAmbientSamples (m_atts.GetOSPRayAOSamples(),       renderer);
        vtkOSPRayRendererNode::SetMinContribution(m_atts.GetOSPRayMinContribution(), renderer);
        vtkOSPRayRendererNode::SetMaxContribution(m_atts.GetOSPRayMaxContribution(), renderer);
    }
#endif
}

#ifdef HAVE_ANARI

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::SetAnariLibrary
//
//  Purpose:
//    Set the ANARI library and device.
//
//  Arguments:
//    anariPass  : the ANARI pass
//
//  Programmer: Kevin Griffin
//  Creation:
//
//  Modifications:
//
// ****************************************************************************

bool
avtVisItVTKRenderer::SetAnariLibrary(vtkAnariPass * const anariPass)
{
    auto anariAttributes = m_atts.GetAnariAttributes();
    
    if(anariPass == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariLibrary] ANARI Pass is NULL" << std::endl;
        return false;
    }

    auto libraryName = !anariAttributes.GetAnariLibrary().empty() ? anariAttributes.GetAnariLibrary()
                                                                  : "environment";
    auto deviceName = anariAttributes.GetAnariLibrarySubtype();

    auto* ad = anariPass->GetAnariDevice();
    const bool success = ad->SetupAnariDeviceFromLibrary(libraryName.c_str(), deviceName.c_str());

    debug5 << "[ANARI::Volume] Back-end Name: " << libraryName.c_str() << std::endl;
    return success;
}

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::SetRendererSubtype
//
//  Purpose:
//    Set the ANARI Renderer subtype.
//
//  Arguments:
//    anariPass  : the ANARI pass
//
//  Programmer: Kevin Griffin
//  Creation:
//
//  Modifications:
//
// ****************************************************************************

void 
avtVisItVTKRenderer::SetAnariRendererSubtype(vtkAnariPass * const anariPass)
{
    if(anariPass == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariRendererSubtype] ANARI Pass is NULL" << std::endl;
        return;
    }

    auto* ar = anariPass->GetAnariRenderer();
    if(ar == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariRendererSubtype] ANARI Renderer is NULL" << std::endl;
        return;
    }

    auto subtype = m_atts.GetAnariAttributes().GetAnariRendererSubtype();
    ar->SetSubtype(subtype.c_str());
    debug5 << "[ANARI::Volume] Renderer subtype: " << subtype.c_str() << std::endl;
}

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::SetAnariRendererParameters
//
//  Purpose:
//    Set the ANARI Renderer parameters. This method is called when the user
//    is using the ANARI Renderer with a non-USD device.
//
//  Arguments:
//    anariPass  : the ANARI pass
//
//  Programmer: Kevin Griffin
//  Creation:
//
//  Modifications:
//
// ****************************************************************************

void
avtVisItVTKRenderer::SetAnariRendererParameters(vtkAnariPass * const anariPass)
{
    if(anariPass == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariRendererParameters] ANARI Pass is NULL" << std::endl;
        return;
    }

    auto anariDevice = anariPass->GetAnariDevice()->GetHandle();
    auto anariRenderer = anariPass->GetAnariRenderer()->GetHandle();

    if(anariDevice == nullptr || anariRenderer == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariRendererParameters] ANARI handle is NULL" << std::endl;
        return;
    }

    auto anariAttributes = m_atts.GetAnariAttributes();
    auto rendererParams = anariAttributes.GetAnariRendererParameters();
    const ANARIParameter *parameterList =
            static_cast<const ANARIParameter*>(anariGetObjectInfo(anariDevice,
                                                                  ANARI_RENDERER,
                                                                  anariAttributes.GetAnariRendererSubtype().c_str(),
                                                                  "parameter",
                                                                  ANARI_PARAMETER_LIST));
    
    for (const auto& rendererParam : rendererParams)
    {
        std::string key = rendererParam.substr(0, rendererParam.find(";"));
        std::string value = rendererParam.substr(rendererParam.find(";") + 1);
        std::istringstream iss(value);
        anari::DataType dataType = ANARI_UNKNOWN;

        for (const ANARIParameter *param = parameterList; param && param->name != nullptr; ++param)
        {
            if (key == param->name)
            {
                dataType = param->type;
            }
        }

        switch (dataType)
        {
        case ANARI_BOOL: case ANARI_INT32: case ANARI_FLOAT32: case ANARI_FLOAT64:
            if (dataType == ANARI_BOOL)
            {
                int intVal;
                iss >> intVal;
                bool boolVal = (intVal == 1);
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), boolVal);
            }
            else if (dataType == ANARI_INT32)
            {
                int intVal;
                iss >> intVal;
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), intVal);
            }
            else if (dataType == ANARI_FLOAT32)
            {
                float floatVal;
                iss >> floatVal;
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), floatVal);
            }
            else if (dataType == ANARI_FLOAT64)
            {
                double doubleVal;
                iss >> doubleVal;
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), doubleVal);
            }
            break;
        case ANARI_INT32_VEC3: case ANARI_FLOAT32_VEC3: case ANARI_FLOAT64_VEC3:
            if (dataType == ANARI_INT32_VEC3)
            {
                int intVals[3];
                iss >> intVals[0] >> intVals[1] >> intVals[2];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_INT32_VEC3, intVals);
            }
            else if (dataType == ANARI_FLOAT32_VEC3)
            {
                float floatVals[3];
                iss >> floatVals[0] >> floatVals[1] >> floatVals[2];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_FLOAT32_VEC3, floatVals);
            }
            else if (dataType == ANARI_FLOAT64_VEC3)
            {
                double doubleVals[3];
                iss >> doubleVals[0] >> doubleVals[1] >> doubleVals[2];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_FLOAT64_VEC3, doubleVals);
            }
            break;
        case ANARI_INT32_VEC4: case ANARI_FLOAT32_VEC4: case ANARI_FLOAT64_VEC4:
            if (dataType == ANARI_INT32_VEC4)
            {
                int intVals[4];
                iss >> intVals[0] >> intVals[1] >> intVals[2] >> intVals[3];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_INT32_VEC4, intVals);
            }
            else if (dataType == ANARI_FLOAT32_VEC4)
            {
                float floatVals[4];
                iss >> floatVals[0] >> floatVals[1] >> floatVals[2] >> floatVals[3];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_FLOAT32_VEC4, floatVals);
            }
            else if (dataType == ANARI_FLOAT64_VEC4)
            {
                double doubleVals[4];
                iss >> doubleVals[0] >> doubleVals[1] >> doubleVals[2] >> doubleVals[3];
                anari::setParameter(anariDevice, anariRenderer, key.c_str(), ANARI_FLOAT64_VEC4, doubleVals);
            }
            break;
        case ANARI_STRING:
            anari::setParameter(anariDevice, anariRenderer, key.c_str(), value.c_str());
            break;
        default:
            debug5 << "ANARI Datatype (" << dataType << ") Not Supported: " << key << " = " << value << std::endl;
            break;
        }
    }

    anari::commitParameters(anariDevice, anariRenderer);
}

// ****************************************************************************
//  Method:  avtVisItVTKRenderer::SetAnariUsdParameters
//
//  Purpose:
//    Set the ANARI USD parameters. This method is called when the user
//    is using the ANARI Renderer with a USD device.
//
//  Arguments:
//    anariPass  : the ANARI pass
//
//  Programmer: Kevin Griffin
//  Creation:
//
//  Modifications:
//
// ****************************************************************************

void
avtVisItVTKRenderer::SetAnariUSDParameters(vtkAnariPass * const anariPass)
{
    if(anariPass == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariUSDParameters] ANARI Pass is NULL" << std::endl;
        return;
    }

    auto anariDevice = anariPass->GetAnariDevice()->GetHandle();

    if(anariDevice == nullptr)
    {
        debug5 << "[ANARI::Volume::SetAnariUSDParameters] Device is NULL" << std::endl;
        return;
    }

    AnariAttributes anariAtts = m_atts.GetAnariAttributes();
    const ANARIParameter *parameterList =
            static_cast<const ANARIParameter*>(anariGetObjectInfo(anariDevice,
                                                                  ANARI_DEVICE,
                                                                  anariAtts.GetAnariLibrarySubtype().c_str(),
                                                                  "parameter",
                                                                  ANARI_PARAMETER_LIST));

    auto usdParams = anariAtts.GetAnariUSDParameters();

    for (const auto& usdParam : usdParams)
    {
        std::string key = usdParam.substr(0, usdParam.find(";"));
        std::string value = usdParam.substr(usdParam.find(";") + 1);
        std::istringstream iss(value);
        anari::DataType dataType = ANARI_UNKNOWN;

        debug5 << "[ANARI::Volume] USD Device Parameter: " << key << " = " << value << std::endl;

        for (const ANARIParameter *param = parameterList; param && param->name != nullptr; ++param)
        {
            if (key == param->name)
            {
                dataType = param->type;
            }
        }

        switch (dataType)
        {
        case ANARI_BOOL: case ANARI_INT32: case ANARI_FLOAT32: case ANARI_FLOAT64:
            if (dataType == ANARI_BOOL)
            {
                int intVal;
                iss >> intVal;
                bool boolVal = (intVal == 1);
                anari::setParameter(anariDevice, anariDevice, key.c_str(), boolVal);
            }
            else if (dataType == ANARI_INT32)
            {
                int intVal;
                iss >> intVal;
                anari::setParameter(anariDevice, anariDevice, key.c_str(), intVal);
            }
            else if (dataType == ANARI_FLOAT32)
            {
                float floatVal;
                iss >> floatVal;
                anari::setParameter(anariDevice, anariDevice, key.c_str(), floatVal);
            }
            else if (dataType == ANARI_FLOAT64)
            {
                double doubleVal;
                iss >> doubleVal;
                anari::setParameter(anariDevice, anariDevice, key.c_str(), doubleVal);
            }
            break;
        case ANARI_STRING:
            anari::setParameter(anariDevice, anariDevice, key.c_str(), dataType, value.c_str());
            break;
        default:
            debug5 << "[ANARI::Volume] Datatype (" << dataType << ") Not Supported: " << key << " = " << value << std::endl;
            break;
        }
    }

    anari::commitParameters(anariDevice, anariDevice);
}
#endif
