// X3DNodeFactory.cpp
// Auto-generated: the registry definition (compiled once into the node lib).
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/X3DNode.hpp"

namespace x3d::nodes {

namespace factory_detail {
std::shared_ptr<X3DNode> createAcousticProperties();
std::shared_ptr<X3DNode> createAnalyser();
std::shared_ptr<X3DNode> createAnchor();
std::shared_ptr<X3DNode> createAppearance();
std::shared_ptr<X3DNode> createArc2D();
std::shared_ptr<X3DNode> createArcClose2D();
std::shared_ptr<X3DNode> createAudioClip();
std::shared_ptr<X3DNode> createAudioDestination();
std::shared_ptr<X3DNode> createBackground();
std::shared_ptr<X3DNode> createBallJoint();
std::shared_ptr<X3DNode> createBillboard();
std::shared_ptr<X3DNode> createBiquadFilter();
std::shared_ptr<X3DNode> createBlendedVolumeStyle();
std::shared_ptr<X3DNode> createBooleanFilter();
std::shared_ptr<X3DNode> createBooleanSequencer();
std::shared_ptr<X3DNode> createBooleanToggle();
std::shared_ptr<X3DNode> createBooleanTrigger();
std::shared_ptr<X3DNode> createBoundaryEnhancementVolumeStyle();
std::shared_ptr<X3DNode> createBoundedPhysicsModel();
std::shared_ptr<X3DNode> createBox();
std::shared_ptr<X3DNode> createBufferAudioSource();
std::shared_ptr<X3DNode> createCADAssembly();
std::shared_ptr<X3DNode> createCADFace();
std::shared_ptr<X3DNode> createCADLayer();
std::shared_ptr<X3DNode> createCADPart();
std::shared_ptr<X3DNode> createCartoonVolumeStyle();
std::shared_ptr<X3DNode> createChannelMerger();
std::shared_ptr<X3DNode> createChannelSelector();
std::shared_ptr<X3DNode> createChannelSplitter();
std::shared_ptr<X3DNode> createCircle2D();
std::shared_ptr<X3DNode> createClipPlane();
std::shared_ptr<X3DNode> createCollidableOffset();
std::shared_ptr<X3DNode> createCollidableShape();
std::shared_ptr<X3DNode> createCollision();
std::shared_ptr<X3DNode> createCollisionCollection();
std::shared_ptr<X3DNode> createCollisionSensor();
std::shared_ptr<X3DNode> createCollisionSpace();
std::shared_ptr<X3DNode> createColor();
std::shared_ptr<X3DNode> createColorChaser();
std::shared_ptr<X3DNode> createColorDamper();
std::shared_ptr<X3DNode> createColorInterpolator();
std::shared_ptr<X3DNode> createColorRGBA();
std::shared_ptr<X3DNode> createComposedCubeMapTexture();
std::shared_ptr<X3DNode> createComposedShader();
std::shared_ptr<X3DNode> createComposedTexture3D();
std::shared_ptr<X3DNode> createComposedVolumeStyle();
std::shared_ptr<X3DNode> createCone();
std::shared_ptr<X3DNode> createConeEmitter();
std::shared_ptr<X3DNode> createContact();
std::shared_ptr<X3DNode> createContour2D();
std::shared_ptr<X3DNode> createContourPolyline2D();
std::shared_ptr<X3DNode> createConvolver();
std::shared_ptr<X3DNode> createCoordinate();
std::shared_ptr<X3DNode> createCoordinateChaser();
std::shared_ptr<X3DNode> createCoordinateDamper();
std::shared_ptr<X3DNode> createCoordinateDouble();
std::shared_ptr<X3DNode> createCoordinateInterpolator();
std::shared_ptr<X3DNode> createCoordinateInterpolator2D();
std::shared_ptr<X3DNode> createCylinder();
std::shared_ptr<X3DNode> createCylinderSensor();
std::shared_ptr<X3DNode> createDISEntityManager();
std::shared_ptr<X3DNode> createDISEntityTypeMapping();
std::shared_ptr<X3DNode> createDelay();
std::shared_ptr<X3DNode> createDirectionalLight();
std::shared_ptr<X3DNode> createDisk2D();
std::shared_ptr<X3DNode> createDoubleAxisHingeJoint();
std::shared_ptr<X3DNode> createDynamicsCompressor();
std::shared_ptr<X3DNode> createEaseInEaseOut();
std::shared_ptr<X3DNode> createEdgeEnhancementVolumeStyle();
std::shared_ptr<X3DNode> createElevationGrid();
std::shared_ptr<X3DNode> createEnvironmentLight();
std::shared_ptr<X3DNode> createEspduTransform();
std::shared_ptr<X3DNode> createExplosionEmitter();
std::shared_ptr<X3DNode> createExtrusion();
std::shared_ptr<X3DNode> createFillProperties();
std::shared_ptr<X3DNode> createFloatVertexAttribute();
std::shared_ptr<X3DNode> createFog();
std::shared_ptr<X3DNode> createFogCoordinate();
std::shared_ptr<X3DNode> createFontLibrary();
std::shared_ptr<X3DNode> createFontStyle();
std::shared_ptr<X3DNode> createForcePhysicsModel();
std::shared_ptr<X3DNode> createGain();
std::shared_ptr<X3DNode> createGaussianSplats();
std::shared_ptr<X3DNode> createGeneratedCubeMapTexture();
std::shared_ptr<X3DNode> createGeoCoordinate();
std::shared_ptr<X3DNode> createGeoElevationGrid();
std::shared_ptr<X3DNode> createGeoLOD();
std::shared_ptr<X3DNode> createGeoLocation();
std::shared_ptr<X3DNode> createGeoMetadata();
std::shared_ptr<X3DNode> createGeoOrigin();
std::shared_ptr<X3DNode> createGeoPositionInterpolator();
std::shared_ptr<X3DNode> createGeoProximitySensor();
std::shared_ptr<X3DNode> createGeoTouchSensor();
std::shared_ptr<X3DNode> createGeoTransform();
std::shared_ptr<X3DNode> createGeoViewpoint();
std::shared_ptr<X3DNode> createGroup();
std::shared_ptr<X3DNode> createHAnimDisplacer();
std::shared_ptr<X3DNode> createHAnimHumanoid();
std::shared_ptr<X3DNode> createHAnimJoint();
std::shared_ptr<X3DNode> createHAnimMotion();
std::shared_ptr<X3DNode> createHAnimPose();
std::shared_ptr<X3DNode> createHAnimSegment();
std::shared_ptr<X3DNode> createHAnimSite();
std::shared_ptr<X3DNode> createImageCubeMapTexture();
std::shared_ptr<X3DNode> createImageTexture();
std::shared_ptr<X3DNode> createImageTexture3D();
std::shared_ptr<X3DNode> createIndexedFaceSet();
std::shared_ptr<X3DNode> createIndexedLineSet();
std::shared_ptr<X3DNode> createIndexedQuadSet();
std::shared_ptr<X3DNode> createIndexedTriangleFanSet();
std::shared_ptr<X3DNode> createIndexedTriangleSet();
std::shared_ptr<X3DNode> createIndexedTriangleStripSet();
std::shared_ptr<X3DNode> createInline();
std::shared_ptr<X3DNode> createInlineGeometry();
std::shared_ptr<X3DNode> createIntegerSequencer();
std::shared_ptr<X3DNode> createIntegerTrigger();
std::shared_ptr<X3DNode> createIsoSurfaceVolumeData();
std::shared_ptr<X3DNode> createKeySensor();
std::shared_ptr<X3DNode> createLOD();
std::shared_ptr<X3DNode> createLayer();
std::shared_ptr<X3DNode> createLayerSet();
std::shared_ptr<X3DNode> createLayout();
std::shared_ptr<X3DNode> createLayoutGroup();
std::shared_ptr<X3DNode> createLayoutLayer();
std::shared_ptr<X3DNode> createLinePickSensor();
std::shared_ptr<X3DNode> createLineProperties();
std::shared_ptr<X3DNode> createLineSet();
std::shared_ptr<X3DNode> createListenerPointSource();
std::shared_ptr<X3DNode> createLoadSensor();
std::shared_ptr<X3DNode> createLocalFog();
std::shared_ptr<X3DNode> createMaterial();
std::shared_ptr<X3DNode> createMatrix3VertexAttribute();
std::shared_ptr<X3DNode> createMatrix4VertexAttribute();
std::shared_ptr<X3DNode> createMetadataBoolean();
std::shared_ptr<X3DNode> createMetadataDouble();
std::shared_ptr<X3DNode> createMetadataFloat();
std::shared_ptr<X3DNode> createMetadataInteger();
std::shared_ptr<X3DNode> createMetadataSet();
std::shared_ptr<X3DNode> createMetadataString();
std::shared_ptr<X3DNode> createMicrophoneSource();
std::shared_ptr<X3DNode> createMotorJoint();
std::shared_ptr<X3DNode> createMovieTexture();
std::shared_ptr<X3DNode> createMultiTexture();
std::shared_ptr<X3DNode> createMultiTextureCoordinate();
std::shared_ptr<X3DNode> createMultiTextureTransform();
std::shared_ptr<X3DNode> createNavigationInfo();
std::shared_ptr<X3DNode> createNormal();
std::shared_ptr<X3DNode> createNormalInterpolator();
std::shared_ptr<X3DNode> createNurbsCurve();
std::shared_ptr<X3DNode> createNurbsCurve2D();
std::shared_ptr<X3DNode> createNurbsOrientationInterpolator();
std::shared_ptr<X3DNode> createNurbsPatchSurface();
std::shared_ptr<X3DNode> createNurbsPositionInterpolator();
std::shared_ptr<X3DNode> createNurbsSet();
std::shared_ptr<X3DNode> createNurbsSurfaceInterpolator();
std::shared_ptr<X3DNode> createNurbsSweptSurface();
std::shared_ptr<X3DNode> createNurbsSwungSurface();
std::shared_ptr<X3DNode> createNurbsTextureCoordinate();
std::shared_ptr<X3DNode> createNurbsTrimmedSurface();
std::shared_ptr<X3DNode> createOpacityMapVolumeStyle();
std::shared_ptr<X3DNode> createOrientationChaser();
std::shared_ptr<X3DNode> createOrientationDamper();
std::shared_ptr<X3DNode> createOrientationInterpolator();
std::shared_ptr<X3DNode> createOrthoViewpoint();
std::shared_ptr<X3DNode> createOscillatorSource();
std::shared_ptr<X3DNode> createPackagedShader();
std::shared_ptr<X3DNode> createParticleSystem();
std::shared_ptr<X3DNode> createPeriodicWave();
std::shared_ptr<X3DNode> createPhysicalMaterial();
std::shared_ptr<X3DNode> createPickableGroup();
std::shared_ptr<X3DNode> createPixelTexture();
std::shared_ptr<X3DNode> createPixelTexture3D();
std::shared_ptr<X3DNode> createPlaneSensor();
std::shared_ptr<X3DNode> createPointEmitter();
std::shared_ptr<X3DNode> createPointLight();
std::shared_ptr<X3DNode> createPointPickSensor();
std::shared_ptr<X3DNode> createPointProperties();
std::shared_ptr<X3DNode> createPointSet();
std::shared_ptr<X3DNode> createPolyline2D();
std::shared_ptr<X3DNode> createPolylineEmitter();
std::shared_ptr<X3DNode> createPolypoint2D();
std::shared_ptr<X3DNode> createPositionChaser();
std::shared_ptr<X3DNode> createPositionChaser2D();
std::shared_ptr<X3DNode> createPositionDamper();
std::shared_ptr<X3DNode> createPositionDamper2D();
std::shared_ptr<X3DNode> createPositionInterpolator();
std::shared_ptr<X3DNode> createPositionInterpolator2D();
std::shared_ptr<X3DNode> createPrimitivePickSensor();
std::shared_ptr<X3DNode> createProgramShader();
std::shared_ptr<X3DNode> createProjectionVolumeStyle();
std::shared_ptr<X3DNode> createProtoInstance();
std::shared_ptr<X3DNode> createProximitySensor();
std::shared_ptr<X3DNode> createQuadSet();
std::shared_ptr<X3DNode> createReceiverPdu();
std::shared_ptr<X3DNode> createRectangle2D();
std::shared_ptr<X3DNode> createRenderedTexture();
std::shared_ptr<X3DNode> createRigidBody();
std::shared_ptr<X3DNode> createRigidBodyCollection();
std::shared_ptr<X3DNode> createScalarChaser();
std::shared_ptr<X3DNode> createScalarDamper();
std::shared_ptr<X3DNode> createScalarInterpolator();
std::shared_ptr<X3DNode> createScreenFontStyle();
std::shared_ptr<X3DNode> createScreenGroup();
std::shared_ptr<X3DNode> createScript();
std::shared_ptr<X3DNode> createSegmentedVolumeData();
std::shared_ptr<X3DNode> createShadedVolumeStyle();
std::shared_ptr<X3DNode> createShaderPart();
std::shared_ptr<X3DNode> createShaderProgram();
std::shared_ptr<X3DNode> createShape();
std::shared_ptr<X3DNode> createSignalPdu();
std::shared_ptr<X3DNode> createSilhouetteEnhancementVolumeStyle();
std::shared_ptr<X3DNode> createSingleAxisHingeJoint();
std::shared_ptr<X3DNode> createSliderJoint();
std::shared_ptr<X3DNode> createSound();
std::shared_ptr<X3DNode> createSpatialSound();
std::shared_ptr<X3DNode> createSphere();
std::shared_ptr<X3DNode> createSphereSensor();
std::shared_ptr<X3DNode> createSplinePositionInterpolator();
std::shared_ptr<X3DNode> createSplinePositionInterpolator2D();
std::shared_ptr<X3DNode> createSplineScalarInterpolator();
std::shared_ptr<X3DNode> createSpotLight();
std::shared_ptr<X3DNode> createSquadOrientationInterpolator();
std::shared_ptr<X3DNode> createStaticGroup();
std::shared_ptr<X3DNode> createStreamAudioDestination();
std::shared_ptr<X3DNode> createStreamAudioSource();
std::shared_ptr<X3DNode> createStringSensor();
std::shared_ptr<X3DNode> createSurfaceEmitter();
std::shared_ptr<X3DNode> createSwitch();
std::shared_ptr<X3DNode> createTangent();
std::shared_ptr<X3DNode> createTexCoordChaser2D();
std::shared_ptr<X3DNode> createTexCoordDamper2D();
std::shared_ptr<X3DNode> createText();
std::shared_ptr<X3DNode> createTextureBackground();
std::shared_ptr<X3DNode> createTextureCoordinate();
std::shared_ptr<X3DNode> createTextureCoordinate3D();
std::shared_ptr<X3DNode> createTextureCoordinate4D();
std::shared_ptr<X3DNode> createTextureCoordinateGenerator();
std::shared_ptr<X3DNode> createTextureProjector();
std::shared_ptr<X3DNode> createTextureProjectorParallel();
std::shared_ptr<X3DNode> createTextureProperties();
std::shared_ptr<X3DNode> createTextureTransform();
std::shared_ptr<X3DNode> createTextureTransform3D();
std::shared_ptr<X3DNode> createTextureTransformMatrix3D();
std::shared_ptr<X3DNode> createTimeSensor();
std::shared_ptr<X3DNode> createTimeTrigger();
std::shared_ptr<X3DNode> createToneMappedVolumeStyle();
std::shared_ptr<X3DNode> createTouchSensor();
std::shared_ptr<X3DNode> createTransform();
std::shared_ptr<X3DNode> createTransformSensor();
std::shared_ptr<X3DNode> createTransmitterPdu();
std::shared_ptr<X3DNode> createTriangleFanSet();
std::shared_ptr<X3DNode> createTriangleSet();
std::shared_ptr<X3DNode> createTriangleSet2D();
std::shared_ptr<X3DNode> createTriangleStripSet();
std::shared_ptr<X3DNode> createTwoSidedMaterial();
std::shared_ptr<X3DNode> createUniversalJoint();
std::shared_ptr<X3DNode> createUnlitMaterial();
std::shared_ptr<X3DNode> createViewpoint();
std::shared_ptr<X3DNode> createViewpointGroup();
std::shared_ptr<X3DNode> createViewport();
std::shared_ptr<X3DNode> createVisibilitySensor();
std::shared_ptr<X3DNode> createVolumeData();
std::shared_ptr<X3DNode> createVolumeEmitter();
std::shared_ptr<X3DNode> createVolumePickSensor();
std::shared_ptr<X3DNode> createWaveShaper();
std::shared_ptr<X3DNode> createWindPhysicsModel();
std::shared_ptr<X3DNode> createWorldInfo();

core::SFNode cloneAcousticProperties(const X3DNode&, Remap&);
core::SFNode cloneAnalyser(const X3DNode&, Remap&);
core::SFNode cloneAnchor(const X3DNode&, Remap&);
core::SFNode cloneAppearance(const X3DNode&, Remap&);
core::SFNode cloneArc2D(const X3DNode&, Remap&);
core::SFNode cloneArcClose2D(const X3DNode&, Remap&);
core::SFNode cloneAudioClip(const X3DNode&, Remap&);
core::SFNode cloneAudioDestination(const X3DNode&, Remap&);
core::SFNode cloneBackground(const X3DNode&, Remap&);
core::SFNode cloneBallJoint(const X3DNode&, Remap&);
core::SFNode cloneBillboard(const X3DNode&, Remap&);
core::SFNode cloneBiquadFilter(const X3DNode&, Remap&);
core::SFNode cloneBlendedVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneBooleanFilter(const X3DNode&, Remap&);
core::SFNode cloneBooleanSequencer(const X3DNode&, Remap&);
core::SFNode cloneBooleanToggle(const X3DNode&, Remap&);
core::SFNode cloneBooleanTrigger(const X3DNode&, Remap&);
core::SFNode cloneBoundaryEnhancementVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneBoundedPhysicsModel(const X3DNode&, Remap&);
core::SFNode cloneBox(const X3DNode&, Remap&);
core::SFNode cloneBufferAudioSource(const X3DNode&, Remap&);
core::SFNode cloneCADAssembly(const X3DNode&, Remap&);
core::SFNode cloneCADFace(const X3DNode&, Remap&);
core::SFNode cloneCADLayer(const X3DNode&, Remap&);
core::SFNode cloneCADPart(const X3DNode&, Remap&);
core::SFNode cloneCartoonVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneChannelMerger(const X3DNode&, Remap&);
core::SFNode cloneChannelSelector(const X3DNode&, Remap&);
core::SFNode cloneChannelSplitter(const X3DNode&, Remap&);
core::SFNode cloneCircle2D(const X3DNode&, Remap&);
core::SFNode cloneClipPlane(const X3DNode&, Remap&);
core::SFNode cloneCollidableOffset(const X3DNode&, Remap&);
core::SFNode cloneCollidableShape(const X3DNode&, Remap&);
core::SFNode cloneCollision(const X3DNode&, Remap&);
core::SFNode cloneCollisionCollection(const X3DNode&, Remap&);
core::SFNode cloneCollisionSensor(const X3DNode&, Remap&);
core::SFNode cloneCollisionSpace(const X3DNode&, Remap&);
core::SFNode cloneColor(const X3DNode&, Remap&);
core::SFNode cloneColorChaser(const X3DNode&, Remap&);
core::SFNode cloneColorDamper(const X3DNode&, Remap&);
core::SFNode cloneColorInterpolator(const X3DNode&, Remap&);
core::SFNode cloneColorRGBA(const X3DNode&, Remap&);
core::SFNode cloneComposedCubeMapTexture(const X3DNode&, Remap&);
core::SFNode cloneComposedShader(const X3DNode&, Remap&);
core::SFNode cloneComposedTexture3D(const X3DNode&, Remap&);
core::SFNode cloneComposedVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneCone(const X3DNode&, Remap&);
core::SFNode cloneConeEmitter(const X3DNode&, Remap&);
core::SFNode cloneContact(const X3DNode&, Remap&);
core::SFNode cloneContour2D(const X3DNode&, Remap&);
core::SFNode cloneContourPolyline2D(const X3DNode&, Remap&);
core::SFNode cloneConvolver(const X3DNode&, Remap&);
core::SFNode cloneCoordinate(const X3DNode&, Remap&);
core::SFNode cloneCoordinateChaser(const X3DNode&, Remap&);
core::SFNode cloneCoordinateDamper(const X3DNode&, Remap&);
core::SFNode cloneCoordinateDouble(const X3DNode&, Remap&);
core::SFNode cloneCoordinateInterpolator(const X3DNode&, Remap&);
core::SFNode cloneCoordinateInterpolator2D(const X3DNode&, Remap&);
core::SFNode cloneCylinder(const X3DNode&, Remap&);
core::SFNode cloneCylinderSensor(const X3DNode&, Remap&);
core::SFNode cloneDISEntityManager(const X3DNode&, Remap&);
core::SFNode cloneDISEntityTypeMapping(const X3DNode&, Remap&);
core::SFNode cloneDelay(const X3DNode&, Remap&);
core::SFNode cloneDirectionalLight(const X3DNode&, Remap&);
core::SFNode cloneDisk2D(const X3DNode&, Remap&);
core::SFNode cloneDoubleAxisHingeJoint(const X3DNode&, Remap&);
core::SFNode cloneDynamicsCompressor(const X3DNode&, Remap&);
core::SFNode cloneEaseInEaseOut(const X3DNode&, Remap&);
core::SFNode cloneEdgeEnhancementVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneElevationGrid(const X3DNode&, Remap&);
core::SFNode cloneEnvironmentLight(const X3DNode&, Remap&);
core::SFNode cloneEspduTransform(const X3DNode&, Remap&);
core::SFNode cloneExplosionEmitter(const X3DNode&, Remap&);
core::SFNode cloneExtrusion(const X3DNode&, Remap&);
core::SFNode cloneFillProperties(const X3DNode&, Remap&);
core::SFNode cloneFloatVertexAttribute(const X3DNode&, Remap&);
core::SFNode cloneFog(const X3DNode&, Remap&);
core::SFNode cloneFogCoordinate(const X3DNode&, Remap&);
core::SFNode cloneFontLibrary(const X3DNode&, Remap&);
core::SFNode cloneFontStyle(const X3DNode&, Remap&);
core::SFNode cloneForcePhysicsModel(const X3DNode&, Remap&);
core::SFNode cloneGain(const X3DNode&, Remap&);
core::SFNode cloneGaussianSplats(const X3DNode&, Remap&);
core::SFNode cloneGeneratedCubeMapTexture(const X3DNode&, Remap&);
core::SFNode cloneGeoCoordinate(const X3DNode&, Remap&);
core::SFNode cloneGeoElevationGrid(const X3DNode&, Remap&);
core::SFNode cloneGeoLOD(const X3DNode&, Remap&);
core::SFNode cloneGeoLocation(const X3DNode&, Remap&);
core::SFNode cloneGeoMetadata(const X3DNode&, Remap&);
core::SFNode cloneGeoOrigin(const X3DNode&, Remap&);
core::SFNode cloneGeoPositionInterpolator(const X3DNode&, Remap&);
core::SFNode cloneGeoProximitySensor(const X3DNode&, Remap&);
core::SFNode cloneGeoTouchSensor(const X3DNode&, Remap&);
core::SFNode cloneGeoTransform(const X3DNode&, Remap&);
core::SFNode cloneGeoViewpoint(const X3DNode&, Remap&);
core::SFNode cloneGroup(const X3DNode&, Remap&);
core::SFNode cloneHAnimDisplacer(const X3DNode&, Remap&);
core::SFNode cloneHAnimHumanoid(const X3DNode&, Remap&);
core::SFNode cloneHAnimJoint(const X3DNode&, Remap&);
core::SFNode cloneHAnimMotion(const X3DNode&, Remap&);
core::SFNode cloneHAnimPose(const X3DNode&, Remap&);
core::SFNode cloneHAnimSegment(const X3DNode&, Remap&);
core::SFNode cloneHAnimSite(const X3DNode&, Remap&);
core::SFNode cloneImageCubeMapTexture(const X3DNode&, Remap&);
core::SFNode cloneImageTexture(const X3DNode&, Remap&);
core::SFNode cloneImageTexture3D(const X3DNode&, Remap&);
core::SFNode cloneIndexedFaceSet(const X3DNode&, Remap&);
core::SFNode cloneIndexedLineSet(const X3DNode&, Remap&);
core::SFNode cloneIndexedQuadSet(const X3DNode&, Remap&);
core::SFNode cloneIndexedTriangleFanSet(const X3DNode&, Remap&);
core::SFNode cloneIndexedTriangleSet(const X3DNode&, Remap&);
core::SFNode cloneIndexedTriangleStripSet(const X3DNode&, Remap&);
core::SFNode cloneInline(const X3DNode&, Remap&);
core::SFNode cloneInlineGeometry(const X3DNode&, Remap&);
core::SFNode cloneIntegerSequencer(const X3DNode&, Remap&);
core::SFNode cloneIntegerTrigger(const X3DNode&, Remap&);
core::SFNode cloneIsoSurfaceVolumeData(const X3DNode&, Remap&);
core::SFNode cloneKeySensor(const X3DNode&, Remap&);
core::SFNode cloneLOD(const X3DNode&, Remap&);
core::SFNode cloneLayer(const X3DNode&, Remap&);
core::SFNode cloneLayerSet(const X3DNode&, Remap&);
core::SFNode cloneLayout(const X3DNode&, Remap&);
core::SFNode cloneLayoutGroup(const X3DNode&, Remap&);
core::SFNode cloneLayoutLayer(const X3DNode&, Remap&);
core::SFNode cloneLinePickSensor(const X3DNode&, Remap&);
core::SFNode cloneLineProperties(const X3DNode&, Remap&);
core::SFNode cloneLineSet(const X3DNode&, Remap&);
core::SFNode cloneListenerPointSource(const X3DNode&, Remap&);
core::SFNode cloneLoadSensor(const X3DNode&, Remap&);
core::SFNode cloneLocalFog(const X3DNode&, Remap&);
core::SFNode cloneMaterial(const X3DNode&, Remap&);
core::SFNode cloneMatrix3VertexAttribute(const X3DNode&, Remap&);
core::SFNode cloneMatrix4VertexAttribute(const X3DNode&, Remap&);
core::SFNode cloneMetadataBoolean(const X3DNode&, Remap&);
core::SFNode cloneMetadataDouble(const X3DNode&, Remap&);
core::SFNode cloneMetadataFloat(const X3DNode&, Remap&);
core::SFNode cloneMetadataInteger(const X3DNode&, Remap&);
core::SFNode cloneMetadataSet(const X3DNode&, Remap&);
core::SFNode cloneMetadataString(const X3DNode&, Remap&);
core::SFNode cloneMicrophoneSource(const X3DNode&, Remap&);
core::SFNode cloneMotorJoint(const X3DNode&, Remap&);
core::SFNode cloneMovieTexture(const X3DNode&, Remap&);
core::SFNode cloneMultiTexture(const X3DNode&, Remap&);
core::SFNode cloneMultiTextureCoordinate(const X3DNode&, Remap&);
core::SFNode cloneMultiTextureTransform(const X3DNode&, Remap&);
core::SFNode cloneNavigationInfo(const X3DNode&, Remap&);
core::SFNode cloneNormal(const X3DNode&, Remap&);
core::SFNode cloneNormalInterpolator(const X3DNode&, Remap&);
core::SFNode cloneNurbsCurve(const X3DNode&, Remap&);
core::SFNode cloneNurbsCurve2D(const X3DNode&, Remap&);
core::SFNode cloneNurbsOrientationInterpolator(const X3DNode&, Remap&);
core::SFNode cloneNurbsPatchSurface(const X3DNode&, Remap&);
core::SFNode cloneNurbsPositionInterpolator(const X3DNode&, Remap&);
core::SFNode cloneNurbsSet(const X3DNode&, Remap&);
core::SFNode cloneNurbsSurfaceInterpolator(const X3DNode&, Remap&);
core::SFNode cloneNurbsSweptSurface(const X3DNode&, Remap&);
core::SFNode cloneNurbsSwungSurface(const X3DNode&, Remap&);
core::SFNode cloneNurbsTextureCoordinate(const X3DNode&, Remap&);
core::SFNode cloneNurbsTrimmedSurface(const X3DNode&, Remap&);
core::SFNode cloneOpacityMapVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneOrientationChaser(const X3DNode&, Remap&);
core::SFNode cloneOrientationDamper(const X3DNode&, Remap&);
core::SFNode cloneOrientationInterpolator(const X3DNode&, Remap&);
core::SFNode cloneOrthoViewpoint(const X3DNode&, Remap&);
core::SFNode cloneOscillatorSource(const X3DNode&, Remap&);
core::SFNode clonePackagedShader(const X3DNode&, Remap&);
core::SFNode cloneParticleSystem(const X3DNode&, Remap&);
core::SFNode clonePeriodicWave(const X3DNode&, Remap&);
core::SFNode clonePhysicalMaterial(const X3DNode&, Remap&);
core::SFNode clonePickableGroup(const X3DNode&, Remap&);
core::SFNode clonePixelTexture(const X3DNode&, Remap&);
core::SFNode clonePixelTexture3D(const X3DNode&, Remap&);
core::SFNode clonePlaneSensor(const X3DNode&, Remap&);
core::SFNode clonePointEmitter(const X3DNode&, Remap&);
core::SFNode clonePointLight(const X3DNode&, Remap&);
core::SFNode clonePointPickSensor(const X3DNode&, Remap&);
core::SFNode clonePointProperties(const X3DNode&, Remap&);
core::SFNode clonePointSet(const X3DNode&, Remap&);
core::SFNode clonePolyline2D(const X3DNode&, Remap&);
core::SFNode clonePolylineEmitter(const X3DNode&, Remap&);
core::SFNode clonePolypoint2D(const X3DNode&, Remap&);
core::SFNode clonePositionChaser(const X3DNode&, Remap&);
core::SFNode clonePositionChaser2D(const X3DNode&, Remap&);
core::SFNode clonePositionDamper(const X3DNode&, Remap&);
core::SFNode clonePositionDamper2D(const X3DNode&, Remap&);
core::SFNode clonePositionInterpolator(const X3DNode&, Remap&);
core::SFNode clonePositionInterpolator2D(const X3DNode&, Remap&);
core::SFNode clonePrimitivePickSensor(const X3DNode&, Remap&);
core::SFNode cloneProgramShader(const X3DNode&, Remap&);
core::SFNode cloneProjectionVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneProtoInstance(const X3DNode&, Remap&);
core::SFNode cloneProximitySensor(const X3DNode&, Remap&);
core::SFNode cloneQuadSet(const X3DNode&, Remap&);
core::SFNode cloneReceiverPdu(const X3DNode&, Remap&);
core::SFNode cloneRectangle2D(const X3DNode&, Remap&);
core::SFNode cloneRenderedTexture(const X3DNode&, Remap&);
core::SFNode cloneRigidBody(const X3DNode&, Remap&);
core::SFNode cloneRigidBodyCollection(const X3DNode&, Remap&);
core::SFNode cloneScalarChaser(const X3DNode&, Remap&);
core::SFNode cloneScalarDamper(const X3DNode&, Remap&);
core::SFNode cloneScalarInterpolator(const X3DNode&, Remap&);
core::SFNode cloneScreenFontStyle(const X3DNode&, Remap&);
core::SFNode cloneScreenGroup(const X3DNode&, Remap&);
core::SFNode cloneScript(const X3DNode&, Remap&);
core::SFNode cloneSegmentedVolumeData(const X3DNode&, Remap&);
core::SFNode cloneShadedVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneShaderPart(const X3DNode&, Remap&);
core::SFNode cloneShaderProgram(const X3DNode&, Remap&);
core::SFNode cloneShape(const X3DNode&, Remap&);
core::SFNode cloneSignalPdu(const X3DNode&, Remap&);
core::SFNode cloneSilhouetteEnhancementVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneSingleAxisHingeJoint(const X3DNode&, Remap&);
core::SFNode cloneSliderJoint(const X3DNode&, Remap&);
core::SFNode cloneSound(const X3DNode&, Remap&);
core::SFNode cloneSpatialSound(const X3DNode&, Remap&);
core::SFNode cloneSphere(const X3DNode&, Remap&);
core::SFNode cloneSphereSensor(const X3DNode&, Remap&);
core::SFNode cloneSplinePositionInterpolator(const X3DNode&, Remap&);
core::SFNode cloneSplinePositionInterpolator2D(const X3DNode&, Remap&);
core::SFNode cloneSplineScalarInterpolator(const X3DNode&, Remap&);
core::SFNode cloneSpotLight(const X3DNode&, Remap&);
core::SFNode cloneSquadOrientationInterpolator(const X3DNode&, Remap&);
core::SFNode cloneStaticGroup(const X3DNode&, Remap&);
core::SFNode cloneStreamAudioDestination(const X3DNode&, Remap&);
core::SFNode cloneStreamAudioSource(const X3DNode&, Remap&);
core::SFNode cloneStringSensor(const X3DNode&, Remap&);
core::SFNode cloneSurfaceEmitter(const X3DNode&, Remap&);
core::SFNode cloneSwitch(const X3DNode&, Remap&);
core::SFNode cloneTangent(const X3DNode&, Remap&);
core::SFNode cloneTexCoordChaser2D(const X3DNode&, Remap&);
core::SFNode cloneTexCoordDamper2D(const X3DNode&, Remap&);
core::SFNode cloneText(const X3DNode&, Remap&);
core::SFNode cloneTextureBackground(const X3DNode&, Remap&);
core::SFNode cloneTextureCoordinate(const X3DNode&, Remap&);
core::SFNode cloneTextureCoordinate3D(const X3DNode&, Remap&);
core::SFNode cloneTextureCoordinate4D(const X3DNode&, Remap&);
core::SFNode cloneTextureCoordinateGenerator(const X3DNode&, Remap&);
core::SFNode cloneTextureProjector(const X3DNode&, Remap&);
core::SFNode cloneTextureProjectorParallel(const X3DNode&, Remap&);
core::SFNode cloneTextureProperties(const X3DNode&, Remap&);
core::SFNode cloneTextureTransform(const X3DNode&, Remap&);
core::SFNode cloneTextureTransform3D(const X3DNode&, Remap&);
core::SFNode cloneTextureTransformMatrix3D(const X3DNode&, Remap&);
core::SFNode cloneTimeSensor(const X3DNode&, Remap&);
core::SFNode cloneTimeTrigger(const X3DNode&, Remap&);
core::SFNode cloneToneMappedVolumeStyle(const X3DNode&, Remap&);
core::SFNode cloneTouchSensor(const X3DNode&, Remap&);
core::SFNode cloneTransform(const X3DNode&, Remap&);
core::SFNode cloneTransformSensor(const X3DNode&, Remap&);
core::SFNode cloneTransmitterPdu(const X3DNode&, Remap&);
core::SFNode cloneTriangleFanSet(const X3DNode&, Remap&);
core::SFNode cloneTriangleSet(const X3DNode&, Remap&);
core::SFNode cloneTriangleSet2D(const X3DNode&, Remap&);
core::SFNode cloneTriangleStripSet(const X3DNode&, Remap&);
core::SFNode cloneTwoSidedMaterial(const X3DNode&, Remap&);
core::SFNode cloneUniversalJoint(const X3DNode&, Remap&);
core::SFNode cloneUnlitMaterial(const X3DNode&, Remap&);
core::SFNode cloneViewpoint(const X3DNode&, Remap&);
core::SFNode cloneViewpointGroup(const X3DNode&, Remap&);
core::SFNode cloneViewport(const X3DNode&, Remap&);
core::SFNode cloneVisibilitySensor(const X3DNode&, Remap&);
core::SFNode cloneVolumeData(const X3DNode&, Remap&);
core::SFNode cloneVolumeEmitter(const X3DNode&, Remap&);
core::SFNode cloneVolumePickSensor(const X3DNode&, Remap&);
core::SFNode cloneWaveShaper(const X3DNode&, Remap&);
core::SFNode cloneWindPhysicsModel(const X3DNode&, Remap&);
core::SFNode cloneWorldInfo(const X3DNode&, Remap&);

core::SFNode Remap::operator()(const core::SFNode& node) {
    return node ? clone(node) : nullptr;
}

core::MFNode Remap::operator()(const core::MFNode& nodes) {
    core::MFNode copies;
    copies.reserve(nodes.size());
    for (const auto& node : nodes) copies.push_back((*this)(node));
    return copies;
}

core::SFNode tryClone(const X3DNode& source, Remap& remap) {
    using Clone = core::SFNode (*)(const X3DNode&, Remap&);
    static const std::unordered_map<std::string, Clone> clones = {
        {"AcousticProperties", &cloneAcousticProperties},
        {"Analyser", &cloneAnalyser},
        {"Anchor", &cloneAnchor},
        {"Appearance", &cloneAppearance},
        {"Arc2D", &cloneArc2D},
        {"ArcClose2D", &cloneArcClose2D},
        {"AudioClip", &cloneAudioClip},
        {"AudioDestination", &cloneAudioDestination},
        {"Background", &cloneBackground},
        {"BallJoint", &cloneBallJoint},
        {"Billboard", &cloneBillboard},
        {"BiquadFilter", &cloneBiquadFilter},
        {"BlendedVolumeStyle", &cloneBlendedVolumeStyle},
        {"BooleanFilter", &cloneBooleanFilter},
        {"BooleanSequencer", &cloneBooleanSequencer},
        {"BooleanToggle", &cloneBooleanToggle},
        {"BooleanTrigger", &cloneBooleanTrigger},
        {"BoundaryEnhancementVolumeStyle", &cloneBoundaryEnhancementVolumeStyle},
        {"BoundedPhysicsModel", &cloneBoundedPhysicsModel},
        {"Box", &cloneBox},
        {"BufferAudioSource", &cloneBufferAudioSource},
        {"CADAssembly", &cloneCADAssembly},
        {"CADFace", &cloneCADFace},
        {"CADLayer", &cloneCADLayer},
        {"CADPart", &cloneCADPart},
        {"CartoonVolumeStyle", &cloneCartoonVolumeStyle},
        {"ChannelMerger", &cloneChannelMerger},
        {"ChannelSelector", &cloneChannelSelector},
        {"ChannelSplitter", &cloneChannelSplitter},
        {"Circle2D", &cloneCircle2D},
        {"ClipPlane", &cloneClipPlane},
        {"CollidableOffset", &cloneCollidableOffset},
        {"CollidableShape", &cloneCollidableShape},
        {"Collision", &cloneCollision},
        {"CollisionCollection", &cloneCollisionCollection},
        {"CollisionSensor", &cloneCollisionSensor},
        {"CollisionSpace", &cloneCollisionSpace},
        {"Color", &cloneColor},
        {"ColorChaser", &cloneColorChaser},
        {"ColorDamper", &cloneColorDamper},
        {"ColorInterpolator", &cloneColorInterpolator},
        {"ColorRGBA", &cloneColorRGBA},
        {"ComposedCubeMapTexture", &cloneComposedCubeMapTexture},
        {"ComposedShader", &cloneComposedShader},
        {"ComposedTexture3D", &cloneComposedTexture3D},
        {"ComposedVolumeStyle", &cloneComposedVolumeStyle},
        {"Cone", &cloneCone},
        {"ConeEmitter", &cloneConeEmitter},
        {"Contact", &cloneContact},
        {"Contour2D", &cloneContour2D},
        {"ContourPolyline2D", &cloneContourPolyline2D},
        {"Convolver", &cloneConvolver},
        {"Coordinate", &cloneCoordinate},
        {"CoordinateChaser", &cloneCoordinateChaser},
        {"CoordinateDamper", &cloneCoordinateDamper},
        {"CoordinateDouble", &cloneCoordinateDouble},
        {"CoordinateInterpolator", &cloneCoordinateInterpolator},
        {"CoordinateInterpolator2D", &cloneCoordinateInterpolator2D},
        {"Cylinder", &cloneCylinder},
        {"CylinderSensor", &cloneCylinderSensor},
        {"DISEntityManager", &cloneDISEntityManager},
        {"DISEntityTypeMapping", &cloneDISEntityTypeMapping},
        {"Delay", &cloneDelay},
        {"DirectionalLight", &cloneDirectionalLight},
        {"Disk2D", &cloneDisk2D},
        {"DoubleAxisHingeJoint", &cloneDoubleAxisHingeJoint},
        {"DynamicsCompressor", &cloneDynamicsCompressor},
        {"EaseInEaseOut", &cloneEaseInEaseOut},
        {"EdgeEnhancementVolumeStyle", &cloneEdgeEnhancementVolumeStyle},
        {"ElevationGrid", &cloneElevationGrid},
        {"EnvironmentLight", &cloneEnvironmentLight},
        {"EspduTransform", &cloneEspduTransform},
        {"ExplosionEmitter", &cloneExplosionEmitter},
        {"Extrusion", &cloneExtrusion},
        {"FillProperties", &cloneFillProperties},
        {"FloatVertexAttribute", &cloneFloatVertexAttribute},
        {"Fog", &cloneFog},
        {"FogCoordinate", &cloneFogCoordinate},
        {"FontLibrary", &cloneFontLibrary},
        {"FontStyle", &cloneFontStyle},
        {"ForcePhysicsModel", &cloneForcePhysicsModel},
        {"Gain", &cloneGain},
        {"GaussianSplats", &cloneGaussianSplats},
        {"GeneratedCubeMapTexture", &cloneGeneratedCubeMapTexture},
        {"GeoCoordinate", &cloneGeoCoordinate},
        {"GeoElevationGrid", &cloneGeoElevationGrid},
        {"GeoLOD", &cloneGeoLOD},
        {"GeoLocation", &cloneGeoLocation},
        {"GeoMetadata", &cloneGeoMetadata},
        {"GeoOrigin", &cloneGeoOrigin},
        {"GeoPositionInterpolator", &cloneGeoPositionInterpolator},
        {"GeoProximitySensor", &cloneGeoProximitySensor},
        {"GeoTouchSensor", &cloneGeoTouchSensor},
        {"GeoTransform", &cloneGeoTransform},
        {"GeoViewpoint", &cloneGeoViewpoint},
        {"Group", &cloneGroup},
        {"HAnimDisplacer", &cloneHAnimDisplacer},
        {"HAnimHumanoid", &cloneHAnimHumanoid},
        {"HAnimJoint", &cloneHAnimJoint},
        {"HAnimMotion", &cloneHAnimMotion},
        {"HAnimPose", &cloneHAnimPose},
        {"HAnimSegment", &cloneHAnimSegment},
        {"HAnimSite", &cloneHAnimSite},
        {"ImageCubeMapTexture", &cloneImageCubeMapTexture},
        {"ImageTexture", &cloneImageTexture},
        {"ImageTexture3D", &cloneImageTexture3D},
        {"IndexedFaceSet", &cloneIndexedFaceSet},
        {"IndexedLineSet", &cloneIndexedLineSet},
        {"IndexedQuadSet", &cloneIndexedQuadSet},
        {"IndexedTriangleFanSet", &cloneIndexedTriangleFanSet},
        {"IndexedTriangleSet", &cloneIndexedTriangleSet},
        {"IndexedTriangleStripSet", &cloneIndexedTriangleStripSet},
        {"Inline", &cloneInline},
        {"InlineGeometry", &cloneInlineGeometry},
        {"IntegerSequencer", &cloneIntegerSequencer},
        {"IntegerTrigger", &cloneIntegerTrigger},
        {"IsoSurfaceVolumeData", &cloneIsoSurfaceVolumeData},
        {"KeySensor", &cloneKeySensor},
        {"LOD", &cloneLOD},
        {"Layer", &cloneLayer},
        {"LayerSet", &cloneLayerSet},
        {"Layout", &cloneLayout},
        {"LayoutGroup", &cloneLayoutGroup},
        {"LayoutLayer", &cloneLayoutLayer},
        {"LinePickSensor", &cloneLinePickSensor},
        {"LineProperties", &cloneLineProperties},
        {"LineSet", &cloneLineSet},
        {"ListenerPointSource", &cloneListenerPointSource},
        {"LoadSensor", &cloneLoadSensor},
        {"LocalFog", &cloneLocalFog},
        {"Material", &cloneMaterial},
        {"Matrix3VertexAttribute", &cloneMatrix3VertexAttribute},
        {"Matrix4VertexAttribute", &cloneMatrix4VertexAttribute},
        {"MetadataBoolean", &cloneMetadataBoolean},
        {"MetadataDouble", &cloneMetadataDouble},
        {"MetadataFloat", &cloneMetadataFloat},
        {"MetadataInteger", &cloneMetadataInteger},
        {"MetadataSet", &cloneMetadataSet},
        {"MetadataString", &cloneMetadataString},
        {"MicrophoneSource", &cloneMicrophoneSource},
        {"MotorJoint", &cloneMotorJoint},
        {"MovieTexture", &cloneMovieTexture},
        {"MultiTexture", &cloneMultiTexture},
        {"MultiTextureCoordinate", &cloneMultiTextureCoordinate},
        {"MultiTextureTransform", &cloneMultiTextureTransform},
        {"NavigationInfo", &cloneNavigationInfo},
        {"Normal", &cloneNormal},
        {"NormalInterpolator", &cloneNormalInterpolator},
        {"NurbsCurve", &cloneNurbsCurve},
        {"NurbsCurve2D", &cloneNurbsCurve2D},
        {"NurbsOrientationInterpolator", &cloneNurbsOrientationInterpolator},
        {"NurbsPatchSurface", &cloneNurbsPatchSurface},
        {"NurbsPositionInterpolator", &cloneNurbsPositionInterpolator},
        {"NurbsSet", &cloneNurbsSet},
        {"NurbsSurfaceInterpolator", &cloneNurbsSurfaceInterpolator},
        {"NurbsSweptSurface", &cloneNurbsSweptSurface},
        {"NurbsSwungSurface", &cloneNurbsSwungSurface},
        {"NurbsTextureCoordinate", &cloneNurbsTextureCoordinate},
        {"NurbsTrimmedSurface", &cloneNurbsTrimmedSurface},
        {"OpacityMapVolumeStyle", &cloneOpacityMapVolumeStyle},
        {"OrientationChaser", &cloneOrientationChaser},
        {"OrientationDamper", &cloneOrientationDamper},
        {"OrientationInterpolator", &cloneOrientationInterpolator},
        {"OrthoViewpoint", &cloneOrthoViewpoint},
        {"OscillatorSource", &cloneOscillatorSource},
        {"PackagedShader", &clonePackagedShader},
        {"ParticleSystem", &cloneParticleSystem},
        {"PeriodicWave", &clonePeriodicWave},
        {"PhysicalMaterial", &clonePhysicalMaterial},
        {"PickableGroup", &clonePickableGroup},
        {"PixelTexture", &clonePixelTexture},
        {"PixelTexture3D", &clonePixelTexture3D},
        {"PlaneSensor", &clonePlaneSensor},
        {"PointEmitter", &clonePointEmitter},
        {"PointLight", &clonePointLight},
        {"PointPickSensor", &clonePointPickSensor},
        {"PointProperties", &clonePointProperties},
        {"PointSet", &clonePointSet},
        {"Polyline2D", &clonePolyline2D},
        {"PolylineEmitter", &clonePolylineEmitter},
        {"Polypoint2D", &clonePolypoint2D},
        {"PositionChaser", &clonePositionChaser},
        {"PositionChaser2D", &clonePositionChaser2D},
        {"PositionDamper", &clonePositionDamper},
        {"PositionDamper2D", &clonePositionDamper2D},
        {"PositionInterpolator", &clonePositionInterpolator},
        {"PositionInterpolator2D", &clonePositionInterpolator2D},
        {"PrimitivePickSensor", &clonePrimitivePickSensor},
        {"ProgramShader", &cloneProgramShader},
        {"ProjectionVolumeStyle", &cloneProjectionVolumeStyle},
        {"ProtoInstance", &cloneProtoInstance},
        {"ProximitySensor", &cloneProximitySensor},
        {"QuadSet", &cloneQuadSet},
        {"ReceiverPdu", &cloneReceiverPdu},
        {"Rectangle2D", &cloneRectangle2D},
        {"RenderedTexture", &cloneRenderedTexture},
        {"RigidBody", &cloneRigidBody},
        {"RigidBodyCollection", &cloneRigidBodyCollection},
        {"ScalarChaser", &cloneScalarChaser},
        {"ScalarDamper", &cloneScalarDamper},
        {"ScalarInterpolator", &cloneScalarInterpolator},
        {"ScreenFontStyle", &cloneScreenFontStyle},
        {"ScreenGroup", &cloneScreenGroup},
        {"Script", &cloneScript},
        {"SegmentedVolumeData", &cloneSegmentedVolumeData},
        {"ShadedVolumeStyle", &cloneShadedVolumeStyle},
        {"ShaderPart", &cloneShaderPart},
        {"ShaderProgram", &cloneShaderProgram},
        {"Shape", &cloneShape},
        {"SignalPdu", &cloneSignalPdu},
        {"SilhouetteEnhancementVolumeStyle", &cloneSilhouetteEnhancementVolumeStyle},
        {"SingleAxisHingeJoint", &cloneSingleAxisHingeJoint},
        {"SliderJoint", &cloneSliderJoint},
        {"Sound", &cloneSound},
        {"SpatialSound", &cloneSpatialSound},
        {"Sphere", &cloneSphere},
        {"SphereSensor", &cloneSphereSensor},
        {"SplinePositionInterpolator", &cloneSplinePositionInterpolator},
        {"SplinePositionInterpolator2D", &cloneSplinePositionInterpolator2D},
        {"SplineScalarInterpolator", &cloneSplineScalarInterpolator},
        {"SpotLight", &cloneSpotLight},
        {"SquadOrientationInterpolator", &cloneSquadOrientationInterpolator},
        {"StaticGroup", &cloneStaticGroup},
        {"StreamAudioDestination", &cloneStreamAudioDestination},
        {"StreamAudioSource", &cloneStreamAudioSource},
        {"StringSensor", &cloneStringSensor},
        {"SurfaceEmitter", &cloneSurfaceEmitter},
        {"Switch", &cloneSwitch},
        {"Tangent", &cloneTangent},
        {"TexCoordChaser2D", &cloneTexCoordChaser2D},
        {"TexCoordDamper2D", &cloneTexCoordDamper2D},
        {"Text", &cloneText},
        {"TextureBackground", &cloneTextureBackground},
        {"TextureCoordinate", &cloneTextureCoordinate},
        {"TextureCoordinate3D", &cloneTextureCoordinate3D},
        {"TextureCoordinate4D", &cloneTextureCoordinate4D},
        {"TextureCoordinateGenerator", &cloneTextureCoordinateGenerator},
        {"TextureProjector", &cloneTextureProjector},
        {"TextureProjectorParallel", &cloneTextureProjectorParallel},
        {"TextureProperties", &cloneTextureProperties},
        {"TextureTransform", &cloneTextureTransform},
        {"TextureTransform3D", &cloneTextureTransform3D},
        {"TextureTransformMatrix3D", &cloneTextureTransformMatrix3D},
        {"TimeSensor", &cloneTimeSensor},
        {"TimeTrigger", &cloneTimeTrigger},
        {"ToneMappedVolumeStyle", &cloneToneMappedVolumeStyle},
        {"TouchSensor", &cloneTouchSensor},
        {"Transform", &cloneTransform},
        {"TransformSensor", &cloneTransformSensor},
        {"TransmitterPdu", &cloneTransmitterPdu},
        {"TriangleFanSet", &cloneTriangleFanSet},
        {"TriangleSet", &cloneTriangleSet},
        {"TriangleSet2D", &cloneTriangleSet2D},
        {"TriangleStripSet", &cloneTriangleStripSet},
        {"TwoSidedMaterial", &cloneTwoSidedMaterial},
        {"UniversalJoint", &cloneUniversalJoint},
        {"UnlitMaterial", &cloneUnlitMaterial},
        {"Viewpoint", &cloneViewpoint},
        {"ViewpointGroup", &cloneViewpointGroup},
        {"Viewport", &cloneViewport},
        {"VisibilitySensor", &cloneVisibilitySensor},
        {"VolumeData", &cloneVolumeData},
        {"VolumeEmitter", &cloneVolumeEmitter},
        {"VolumePickSensor", &cloneVolumePickSensor},
        {"WaveShaper", &cloneWaveShaper},
        {"WindPhysicsModel", &cloneWindPhysicsModel},
        {"WorldInfo", &cloneWorldInfo},
    };
    auto it = clones.find(source.nodeTypeName());
    return it == clones.end() ? nullptr : it->second(source, remap);
}
} // namespace factory_detail

const std::unordered_map<std::string, X3DNodeFactory::Creator>&
X3DNodeFactory::registry() {
    static const std::unordered_map<std::string, Creator> reg = {
        {"AcousticProperties", &factory_detail::createAcousticProperties},
        {"Analyser", &factory_detail::createAnalyser},
        {"Anchor", &factory_detail::createAnchor},
        {"Appearance", &factory_detail::createAppearance},
        {"Arc2D", &factory_detail::createArc2D},
        {"ArcClose2D", &factory_detail::createArcClose2D},
        {"AudioClip", &factory_detail::createAudioClip},
        {"AudioDestination", &factory_detail::createAudioDestination},
        {"Background", &factory_detail::createBackground},
        {"BallJoint", &factory_detail::createBallJoint},
        {"Billboard", &factory_detail::createBillboard},
        {"BiquadFilter", &factory_detail::createBiquadFilter},
        {"BlendedVolumeStyle", &factory_detail::createBlendedVolumeStyle},
        {"BooleanFilter", &factory_detail::createBooleanFilter},
        {"BooleanSequencer", &factory_detail::createBooleanSequencer},
        {"BooleanToggle", &factory_detail::createBooleanToggle},
        {"BooleanTrigger", &factory_detail::createBooleanTrigger},
        {"BoundaryEnhancementVolumeStyle", &factory_detail::createBoundaryEnhancementVolumeStyle},
        {"BoundedPhysicsModel", &factory_detail::createBoundedPhysicsModel},
        {"Box", &factory_detail::createBox},
        {"BufferAudioSource", &factory_detail::createBufferAudioSource},
        {"CADAssembly", &factory_detail::createCADAssembly},
        {"CADFace", &factory_detail::createCADFace},
        {"CADLayer", &factory_detail::createCADLayer},
        {"CADPart", &factory_detail::createCADPart},
        {"CartoonVolumeStyle", &factory_detail::createCartoonVolumeStyle},
        {"ChannelMerger", &factory_detail::createChannelMerger},
        {"ChannelSelector", &factory_detail::createChannelSelector},
        {"ChannelSplitter", &factory_detail::createChannelSplitter},
        {"Circle2D", &factory_detail::createCircle2D},
        {"ClipPlane", &factory_detail::createClipPlane},
        {"CollidableOffset", &factory_detail::createCollidableOffset},
        {"CollidableShape", &factory_detail::createCollidableShape},
        {"Collision", &factory_detail::createCollision},
        {"CollisionCollection", &factory_detail::createCollisionCollection},
        {"CollisionSensor", &factory_detail::createCollisionSensor},
        {"CollisionSpace", &factory_detail::createCollisionSpace},
        {"Color", &factory_detail::createColor},
        {"ColorChaser", &factory_detail::createColorChaser},
        {"ColorDamper", &factory_detail::createColorDamper},
        {"ColorInterpolator", &factory_detail::createColorInterpolator},
        {"ColorRGBA", &factory_detail::createColorRGBA},
        {"ComposedCubeMapTexture", &factory_detail::createComposedCubeMapTexture},
        {"ComposedShader", &factory_detail::createComposedShader},
        {"ComposedTexture3D", &factory_detail::createComposedTexture3D},
        {"ComposedVolumeStyle", &factory_detail::createComposedVolumeStyle},
        {"Cone", &factory_detail::createCone},
        {"ConeEmitter", &factory_detail::createConeEmitter},
        {"Contact", &factory_detail::createContact},
        {"Contour2D", &factory_detail::createContour2D},
        {"ContourPolyline2D", &factory_detail::createContourPolyline2D},
        {"Convolver", &factory_detail::createConvolver},
        {"Coordinate", &factory_detail::createCoordinate},
        {"CoordinateChaser", &factory_detail::createCoordinateChaser},
        {"CoordinateDamper", &factory_detail::createCoordinateDamper},
        {"CoordinateDouble", &factory_detail::createCoordinateDouble},
        {"CoordinateInterpolator", &factory_detail::createCoordinateInterpolator},
        {"CoordinateInterpolator2D", &factory_detail::createCoordinateInterpolator2D},
        {"Cylinder", &factory_detail::createCylinder},
        {"CylinderSensor", &factory_detail::createCylinderSensor},
        {"DISEntityManager", &factory_detail::createDISEntityManager},
        {"DISEntityTypeMapping", &factory_detail::createDISEntityTypeMapping},
        {"Delay", &factory_detail::createDelay},
        {"DirectionalLight", &factory_detail::createDirectionalLight},
        {"Disk2D", &factory_detail::createDisk2D},
        {"DoubleAxisHingeJoint", &factory_detail::createDoubleAxisHingeJoint},
        {"DynamicsCompressor", &factory_detail::createDynamicsCompressor},
        {"EaseInEaseOut", &factory_detail::createEaseInEaseOut},
        {"EdgeEnhancementVolumeStyle", &factory_detail::createEdgeEnhancementVolumeStyle},
        {"ElevationGrid", &factory_detail::createElevationGrid},
        {"EnvironmentLight", &factory_detail::createEnvironmentLight},
        {"EspduTransform", &factory_detail::createEspduTransform},
        {"ExplosionEmitter", &factory_detail::createExplosionEmitter},
        {"Extrusion", &factory_detail::createExtrusion},
        {"FillProperties", &factory_detail::createFillProperties},
        {"FloatVertexAttribute", &factory_detail::createFloatVertexAttribute},
        {"Fog", &factory_detail::createFog},
        {"FogCoordinate", &factory_detail::createFogCoordinate},
        {"FontLibrary", &factory_detail::createFontLibrary},
        {"FontStyle", &factory_detail::createFontStyle},
        {"ForcePhysicsModel", &factory_detail::createForcePhysicsModel},
        {"Gain", &factory_detail::createGain},
        {"GaussianSplats", &factory_detail::createGaussianSplats},
        {"GeneratedCubeMapTexture", &factory_detail::createGeneratedCubeMapTexture},
        {"GeoCoordinate", &factory_detail::createGeoCoordinate},
        {"GeoElevationGrid", &factory_detail::createGeoElevationGrid},
        {"GeoLOD", &factory_detail::createGeoLOD},
        {"GeoLocation", &factory_detail::createGeoLocation},
        {"GeoMetadata", &factory_detail::createGeoMetadata},
        {"GeoOrigin", &factory_detail::createGeoOrigin},
        {"GeoPositionInterpolator", &factory_detail::createGeoPositionInterpolator},
        {"GeoProximitySensor", &factory_detail::createGeoProximitySensor},
        {"GeoTouchSensor", &factory_detail::createGeoTouchSensor},
        {"GeoTransform", &factory_detail::createGeoTransform},
        {"GeoViewpoint", &factory_detail::createGeoViewpoint},
        {"Group", &factory_detail::createGroup},
        {"HAnimDisplacer", &factory_detail::createHAnimDisplacer},
        {"HAnimHumanoid", &factory_detail::createHAnimHumanoid},
        {"HAnimJoint", &factory_detail::createHAnimJoint},
        {"HAnimMotion", &factory_detail::createHAnimMotion},
        {"HAnimPose", &factory_detail::createHAnimPose},
        {"HAnimSegment", &factory_detail::createHAnimSegment},
        {"HAnimSite", &factory_detail::createHAnimSite},
        {"ImageCubeMapTexture", &factory_detail::createImageCubeMapTexture},
        {"ImageTexture", &factory_detail::createImageTexture},
        {"ImageTexture3D", &factory_detail::createImageTexture3D},
        {"IndexedFaceSet", &factory_detail::createIndexedFaceSet},
        {"IndexedLineSet", &factory_detail::createIndexedLineSet},
        {"IndexedQuadSet", &factory_detail::createIndexedQuadSet},
        {"IndexedTriangleFanSet", &factory_detail::createIndexedTriangleFanSet},
        {"IndexedTriangleSet", &factory_detail::createIndexedTriangleSet},
        {"IndexedTriangleStripSet", &factory_detail::createIndexedTriangleStripSet},
        {"Inline", &factory_detail::createInline},
        {"InlineGeometry", &factory_detail::createInlineGeometry},
        {"IntegerSequencer", &factory_detail::createIntegerSequencer},
        {"IntegerTrigger", &factory_detail::createIntegerTrigger},
        {"IsoSurfaceVolumeData", &factory_detail::createIsoSurfaceVolumeData},
        {"KeySensor", &factory_detail::createKeySensor},
        {"LOD", &factory_detail::createLOD},
        {"Layer", &factory_detail::createLayer},
        {"LayerSet", &factory_detail::createLayerSet},
        {"Layout", &factory_detail::createLayout},
        {"LayoutGroup", &factory_detail::createLayoutGroup},
        {"LayoutLayer", &factory_detail::createLayoutLayer},
        {"LinePickSensor", &factory_detail::createLinePickSensor},
        {"LineProperties", &factory_detail::createLineProperties},
        {"LineSet", &factory_detail::createLineSet},
        {"ListenerPointSource", &factory_detail::createListenerPointSource},
        {"LoadSensor", &factory_detail::createLoadSensor},
        {"LocalFog", &factory_detail::createLocalFog},
        {"Material", &factory_detail::createMaterial},
        {"Matrix3VertexAttribute", &factory_detail::createMatrix3VertexAttribute},
        {"Matrix4VertexAttribute", &factory_detail::createMatrix4VertexAttribute},
        {"MetadataBoolean", &factory_detail::createMetadataBoolean},
        {"MetadataDouble", &factory_detail::createMetadataDouble},
        {"MetadataFloat", &factory_detail::createMetadataFloat},
        {"MetadataInteger", &factory_detail::createMetadataInteger},
        {"MetadataSet", &factory_detail::createMetadataSet},
        {"MetadataString", &factory_detail::createMetadataString},
        {"MicrophoneSource", &factory_detail::createMicrophoneSource},
        {"MotorJoint", &factory_detail::createMotorJoint},
        {"MovieTexture", &factory_detail::createMovieTexture},
        {"MultiTexture", &factory_detail::createMultiTexture},
        {"MultiTextureCoordinate", &factory_detail::createMultiTextureCoordinate},
        {"MultiTextureTransform", &factory_detail::createMultiTextureTransform},
        {"NavigationInfo", &factory_detail::createNavigationInfo},
        {"Normal", &factory_detail::createNormal},
        {"NormalInterpolator", &factory_detail::createNormalInterpolator},
        {"NurbsCurve", &factory_detail::createNurbsCurve},
        {"NurbsCurve2D", &factory_detail::createNurbsCurve2D},
        {"NurbsOrientationInterpolator", &factory_detail::createNurbsOrientationInterpolator},
        {"NurbsPatchSurface", &factory_detail::createNurbsPatchSurface},
        {"NurbsPositionInterpolator", &factory_detail::createNurbsPositionInterpolator},
        {"NurbsSet", &factory_detail::createNurbsSet},
        {"NurbsSurfaceInterpolator", &factory_detail::createNurbsSurfaceInterpolator},
        {"NurbsSweptSurface", &factory_detail::createNurbsSweptSurface},
        {"NurbsSwungSurface", &factory_detail::createNurbsSwungSurface},
        {"NurbsTextureCoordinate", &factory_detail::createNurbsTextureCoordinate},
        {"NurbsTrimmedSurface", &factory_detail::createNurbsTrimmedSurface},
        {"OpacityMapVolumeStyle", &factory_detail::createOpacityMapVolumeStyle},
        {"OrientationChaser", &factory_detail::createOrientationChaser},
        {"OrientationDamper", &factory_detail::createOrientationDamper},
        {"OrientationInterpolator", &factory_detail::createOrientationInterpolator},
        {"OrthoViewpoint", &factory_detail::createOrthoViewpoint},
        {"OscillatorSource", &factory_detail::createOscillatorSource},
        {"PackagedShader", &factory_detail::createPackagedShader},
        {"ParticleSystem", &factory_detail::createParticleSystem},
        {"PeriodicWave", &factory_detail::createPeriodicWave},
        {"PhysicalMaterial", &factory_detail::createPhysicalMaterial},
        {"PickableGroup", &factory_detail::createPickableGroup},
        {"PixelTexture", &factory_detail::createPixelTexture},
        {"PixelTexture3D", &factory_detail::createPixelTexture3D},
        {"PlaneSensor", &factory_detail::createPlaneSensor},
        {"PointEmitter", &factory_detail::createPointEmitter},
        {"PointLight", &factory_detail::createPointLight},
        {"PointPickSensor", &factory_detail::createPointPickSensor},
        {"PointProperties", &factory_detail::createPointProperties},
        {"PointSet", &factory_detail::createPointSet},
        {"Polyline2D", &factory_detail::createPolyline2D},
        {"PolylineEmitter", &factory_detail::createPolylineEmitter},
        {"Polypoint2D", &factory_detail::createPolypoint2D},
        {"PositionChaser", &factory_detail::createPositionChaser},
        {"PositionChaser2D", &factory_detail::createPositionChaser2D},
        {"PositionDamper", &factory_detail::createPositionDamper},
        {"PositionDamper2D", &factory_detail::createPositionDamper2D},
        {"PositionInterpolator", &factory_detail::createPositionInterpolator},
        {"PositionInterpolator2D", &factory_detail::createPositionInterpolator2D},
        {"PrimitivePickSensor", &factory_detail::createPrimitivePickSensor},
        {"ProgramShader", &factory_detail::createProgramShader},
        {"ProjectionVolumeStyle", &factory_detail::createProjectionVolumeStyle},
        {"ProtoInstance", &factory_detail::createProtoInstance},
        {"ProximitySensor", &factory_detail::createProximitySensor},
        {"QuadSet", &factory_detail::createQuadSet},
        {"ReceiverPdu", &factory_detail::createReceiverPdu},
        {"Rectangle2D", &factory_detail::createRectangle2D},
        {"RenderedTexture", &factory_detail::createRenderedTexture},
        {"RigidBody", &factory_detail::createRigidBody},
        {"RigidBodyCollection", &factory_detail::createRigidBodyCollection},
        {"ScalarChaser", &factory_detail::createScalarChaser},
        {"ScalarDamper", &factory_detail::createScalarDamper},
        {"ScalarInterpolator", &factory_detail::createScalarInterpolator},
        {"ScreenFontStyle", &factory_detail::createScreenFontStyle},
        {"ScreenGroup", &factory_detail::createScreenGroup},
        {"Script", &factory_detail::createScript},
        {"SegmentedVolumeData", &factory_detail::createSegmentedVolumeData},
        {"ShadedVolumeStyle", &factory_detail::createShadedVolumeStyle},
        {"ShaderPart", &factory_detail::createShaderPart},
        {"ShaderProgram", &factory_detail::createShaderProgram},
        {"Shape", &factory_detail::createShape},
        {"SignalPdu", &factory_detail::createSignalPdu},
        {"SilhouetteEnhancementVolumeStyle", &factory_detail::createSilhouetteEnhancementVolumeStyle},
        {"SingleAxisHingeJoint", &factory_detail::createSingleAxisHingeJoint},
        {"SliderJoint", &factory_detail::createSliderJoint},
        {"Sound", &factory_detail::createSound},
        {"SpatialSound", &factory_detail::createSpatialSound},
        {"Sphere", &factory_detail::createSphere},
        {"SphereSensor", &factory_detail::createSphereSensor},
        {"SplinePositionInterpolator", &factory_detail::createSplinePositionInterpolator},
        {"SplinePositionInterpolator2D", &factory_detail::createSplinePositionInterpolator2D},
        {"SplineScalarInterpolator", &factory_detail::createSplineScalarInterpolator},
        {"SpotLight", &factory_detail::createSpotLight},
        {"SquadOrientationInterpolator", &factory_detail::createSquadOrientationInterpolator},
        {"StaticGroup", &factory_detail::createStaticGroup},
        {"StreamAudioDestination", &factory_detail::createStreamAudioDestination},
        {"StreamAudioSource", &factory_detail::createStreamAudioSource},
        {"StringSensor", &factory_detail::createStringSensor},
        {"SurfaceEmitter", &factory_detail::createSurfaceEmitter},
        {"Switch", &factory_detail::createSwitch},
        {"Tangent", &factory_detail::createTangent},
        {"TexCoordChaser2D", &factory_detail::createTexCoordChaser2D},
        {"TexCoordDamper2D", &factory_detail::createTexCoordDamper2D},
        {"Text", &factory_detail::createText},
        {"TextureBackground", &factory_detail::createTextureBackground},
        {"TextureCoordinate", &factory_detail::createTextureCoordinate},
        {"TextureCoordinate3D", &factory_detail::createTextureCoordinate3D},
        {"TextureCoordinate4D", &factory_detail::createTextureCoordinate4D},
        {"TextureCoordinateGenerator", &factory_detail::createTextureCoordinateGenerator},
        {"TextureProjector", &factory_detail::createTextureProjector},
        {"TextureProjectorParallel", &factory_detail::createTextureProjectorParallel},
        {"TextureProperties", &factory_detail::createTextureProperties},
        {"TextureTransform", &factory_detail::createTextureTransform},
        {"TextureTransform3D", &factory_detail::createTextureTransform3D},
        {"TextureTransformMatrix3D", &factory_detail::createTextureTransformMatrix3D},
        {"TimeSensor", &factory_detail::createTimeSensor},
        {"TimeTrigger", &factory_detail::createTimeTrigger},
        {"ToneMappedVolumeStyle", &factory_detail::createToneMappedVolumeStyle},
        {"TouchSensor", &factory_detail::createTouchSensor},
        {"Transform", &factory_detail::createTransform},
        {"TransformSensor", &factory_detail::createTransformSensor},
        {"TransmitterPdu", &factory_detail::createTransmitterPdu},
        {"TriangleFanSet", &factory_detail::createTriangleFanSet},
        {"TriangleSet", &factory_detail::createTriangleSet},
        {"TriangleSet2D", &factory_detail::createTriangleSet2D},
        {"TriangleStripSet", &factory_detail::createTriangleStripSet},
        {"TwoSidedMaterial", &factory_detail::createTwoSidedMaterial},
        {"UniversalJoint", &factory_detail::createUniversalJoint},
        {"UnlitMaterial", &factory_detail::createUnlitMaterial},
        {"Viewpoint", &factory_detail::createViewpoint},
        {"ViewpointGroup", &factory_detail::createViewpointGroup},
        {"Viewport", &factory_detail::createViewport},
        {"VisibilitySensor", &factory_detail::createVisibilitySensor},
        {"VolumeData", &factory_detail::createVolumeData},
        {"VolumeEmitter", &factory_detail::createVolumeEmitter},
        {"VolumePickSensor", &factory_detail::createVolumePickSensor},
        {"WaveShaper", &factory_detail::createWaveShaper},
        {"WindPhysicsModel", &factory_detail::createWindPhysicsModel},
        {"WorldInfo", &factory_detail::createWorldInfo},
    };
    return reg;
}

std::shared_ptr<X3DNode> X3DNodeFactory::create(const std::string& typeName) {
    const auto& reg = registry();
    auto it = reg.find(typeName);
    return it == reg.end() ? nullptr : it->second();
}

std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName) {
    return X3DNodeFactory::create(typeName);
}

} // namespace x3d::nodes
