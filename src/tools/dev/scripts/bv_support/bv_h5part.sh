function bv_h5part_initialize
{
    export DO_H5PART="no"
}

function bv_h5part_enable
{
    DO_H5PART="yes"
    DO_HDF5="yes"
}

function bv_h5part_disable
{
    DO_H5PART="no"
}

function bv_h5part_depends_on
{
    echo "hdf5"
}

function bv_h5part_info
{
    export H5PART_VERSION=${H5PART_VERSION:-"1.6.6"}
    export H5PART_FILE=${H5PART_FILE:-"H5Part-${H5PART_VERSION}.tar.gz"}
    export H5PART_COMPATIBILITY_VERSION=${H5PART_COMPATIBILITY_VERSION:-"1.6"}
    export H5PART_BUILD_DIR=${H5PART_BUILD_DIR:-"H5Part-${H5PART_VERSION}"}
    export H5PART_SHA256_CHECKSUM="10347e7535d1afbb08d51be5feb0ae008f73caf889df08e3f7dde717a99c7571"
}

function bv_h5part_print
{
    printf "%s%s\n" "H5PART_FILE=" "${H5PART_FILE}"
    printf "%s%s\n" "H5PART_VERSION=" "${H5PART_VERSION}"
    printf "%s%s\n" "H5PART_COMPATIBILITY_VERSION=" "${H5PART_COMPATIBILITY_VERSION}"
    printf "%s%s\n" "H5PART_BUILD_DIR=" "${H5PART_BUILD_DIR}"
}

function bv_h5part_print_usage
{
    printf "%-20s %s [%s]\n" "--h5part" "Build H5Part" "$DO_H5PART"
}

function bv_h5part_host_profile
{
    if [[ "$DO_H5PART" == "yes" ]] ; then
        echo >> $HOSTCONF
        echo "##" >> $HOSTCONF
        echo "## H5Part" >> $HOSTCONF
        echo "##" >> $HOSTCONF
        echo "SETUP_APP_VERSION(H5PART $H5PART_VERSION)" >> $HOSTCONF
        echo \
            "VISIT_OPTION_DEFAULT(VISIT_H5PART_DIR \${VISITHOME}/h5part/\${H5PART_VERSION}/\${VISITARCH})" \
            >> $HOSTCONF
        echo \
            "VISIT_OPTION_DEFAULT(VISIT_H5PART_LIBDEP HDF5_LIB TYPE STRING)" \
            >> $HOSTCONF

    fi

}

function bv_h5part_ensure
{
    if [[ "$DO_H5PART" == "yes" ]] ; then
        ensure_built_or_ready "h5part" $H5PART_VERSION $H5PART_BUILD_DIR $H5PART_FILE $H5PART_URL
        if [[ $? != 0 ]] ; then
            ANY_ERRORS="yes"
            DO_H5PART="no"
            error "Unable to build H5Part.  ${H5PART_FILE} not found."
        fi
    fi
}

function apply_h5part_1_6_6_patch
{
    info "Patching H5Part"
    patch -p0 << \EOF
diff -rcN H5Part-1.6.6/src/H5PartTypes-orig.h  H5Part-1.6.6/src/H5PartTypes.h 
*** H5Part-1.6.6/src/H5PartTypes-orig.h	2016-12-14 14:04:41.000000000 -0700
--- H5Part-1.6.6/src/H5PartTypes.h	2016-12-14 14:00:57.000000000 -0700
***************
*** 19,28 ****
  #endif
   ;
  
- #ifndef PARALLEL_IO
- typedef unsigned long		MPI_Comm;
- #endif
- 
  #define H5PART_STEPNAME_LEN	64
  #define H5PART_DATANAME_LEN	64
  
--- 19,24 ----
***************
*** 86,93 ****
  	/**
  	   MPI communicator
  	*/
  	MPI_Comm comm;
! 
  	int throttle;
  
  	struct H5BlockStruct *block;
--- 82,90 ----
  	/**
  	   MPI communicator
  	*/
+ #ifdef PARALLEL_IO
  	MPI_Comm comm;
! #endif
  	int throttle;
  
  	struct H5BlockStruct *block;

diff -rcN H5Part-1.6.6/src/H5Part-orig.h  H5Part-1.6.6/src/H5Part.h
*** H5Part-1.6.6/src/H5Part-orig.h	2016-12-14 14:04:41.000000000 -0700
--- H5Part-1.6.6/src/H5Part.h	        2016-12-14 14:00:57.000000000 -0700
***************
*** 160,165 ****
--- 160,193 ----
  	const h5part_int32_t *array
  	);
  
+ h5part_int64_t
+ H5PartAppendDataFloat64 (
+ 	H5PartFile *f,
+ 	const char *name,
+ 	const h5part_float64_t *array
+ 	);
+ 
+ h5part_int64_t
+ H5PartAppendDataFloat32 (
+ 	H5PartFile *f,
+ 	const char *name,
+ 	const h5part_float32_t *array
+ 	);
+ 
+ h5part_int64_t
+ H5PartAppendDataInt64 (
+ 	H5PartFile *f,
+ 	const char *name,
+ 	const h5part_int64_t *array
+ 	);
+ 
+ h5part_int64_t
+ H5PartAppendDataInt32 (
+ 	H5PartFile *f,
+ 	const char *name,
+ 	const h5part_int32_t *array
+ 	);
+ 
  /*================== File Reading Routines =================*/
  h5part_int64_t
  H5PartSetStep (

diff -rcN H5Part-1.6.6/src/H5Part-orig.c  H5Part-1.6.6/src/H5Part.c
*** H5Part-1.6.6/src/H5Part-orig.c	2016-12-14 14:04:41.000000000 -0700
--- H5Part-1.6.6/src/H5Part.c	        2016-12-14 14:00:57.000000000 -0700
***************
*** 140,146 ****
--- 140,148 ----
  _H5Part_open_file (
  	const char *filename,	/*!< [in] The name of the data file to open. */
  	const char flags,	/*!< [in] The access mode for the file. */
+ #ifdef PARALLEL_IO
  	MPI_Comm comm,		/*!< [in] MPI communicator */
+ #endif	
  	int f_parallel,		/*!< [in] 0 for serial io otherwise parallel */
  	h5part_int64_t align	/*!< [in] Number of bytes for setting alignment,
  					  metadata block size, etc.
***************
*** 166,171 ****
--- 168,175 ----
  	f->xfer_prop = f->dcreate_prop = f->fcreate_prop = H5P_DEFAULT;
  
  	f->access_prop = H5Pcreate (H5P_FILE_ACCESS);
+         H5Pset_fclose_degree(f->access_prop, H5F_CLOSE_SEMI);
+ 	
  	if (f->access_prop < 0) {
  		HANDLE_H5P_CREATE_ERR;
  		goto error_cleanup;
***************
*** 282,288 ****
--- 286,294 ----
  #endif // PARALLEL_IO
  	} else {
  		_is_root_proc = 1;
+ #ifdef PARALLEL_IO
  		f->comm = 0;
+ #endif		
  		f->nprocs = 1;
  		f->myproc = 0;
  		f->pnparticles = 
***************
*** 481,491 ****
  	INIT
  	SET_FNAME ( "H5PartOpenFile" );
  
! 	MPI_Comm comm = 0;	/* dummy */
  	int f_parallel = 0;	/* serial open */
  	int align = 0;		/* no tuning parameters */
  
! 	return _H5Part_open_file ( filename, flags, comm, f_parallel, align );
  }
  
  /*!
--- 487,497 ----
  	INIT
  	SET_FNAME ( "H5PartOpenFile" );
  
! 	/* MPI_Comm comm = 0;	/\* dummy *\/ */
  	int f_parallel = 0;	/* serial open */
  	int align = 0;		/* no tuning parameters */
  
! 	return _H5Part_open_file ( filename, flags, /*comm,*/ f_parallel, align );
  }
  
  /*!
***************
*** 519,528 ****
  	INIT
  	SET_FNAME ( "H5PartOpenFileAlign" );
  
! 	MPI_Comm comm = 0;	/* dummy */
  	int f_parallel = 0;	/* serial open */
  
! 	return _H5Part_open_file ( filename, flags, comm, f_parallel, align );
  }
  
  /*!
--- 525,534 ----
  	INIT
  	SET_FNAME ( "H5PartOpenFileAlign" );
  
! 	/* MPI_Comm comm = 0;	/\* dummy *\/ */
  	int f_parallel = 0;	/* serial open */
  
! 	return _H5Part_open_file ( filename, flags, /*comm,*/ f_parallel, align );
  }
  
  /*!
***************
*** 1277,1282 ****
--- 1283,1487 ----
  	return H5PART_SUCCESS;
  }
  
+ static h5part_int64_t
+ _append_data (
+         H5PartFile *f,          /*!< IN: Handle to open file */
+         const char *name,       /*!< IN: Name to associate array with */
+         const void *array,      /*!< IN: Array to commit to disk */
+         const hid_t type        /*!< IN: Type of data */
+         ) {
+ 
+         herr_t herr;
+         hid_t dataset_id;
+ 
+         char name2[H5PART_DATANAME_LEN];
+         _normalize_dataset_name ( name, name2 );
+ 
+         _H5Part_print_debug (
+                      "Create a dataset[%s] mounted on "
+                      "timestep %lld",
+                      name2, (long long)f->timestep );
+ 
+         if ( f->shape == H5S_ALL ) {
+                 _H5Part_print_warn (
+                      "The view is unset or invalid: please "
+                      "set the view or specify a number of particles." );
+                 return HANDLE_H5PART_BAD_VIEW_ERR ( f->viewstart, f->viewend );
+           return -1;
+         }
+ 
+         H5E_BEGIN_TRY
+         dataset_id = H5Dopen ( f->timegroup, name2
+ #ifndef H5_USE_16_API
+                 , H5P_DEFAULT
+ #endif
+                 );
+         H5E_END_TRY
+ 
+         hid_t dataspace_id, filespace_id;
+ 
+         if ( dataset_id > 0 ) {
+ 
+           hsize_t dims[1] = {f->nparticles}; // dataset dimensions
+           hsize_t dims_in[1] = {0};          // incoming dimensions
+           hsize_t dims_out[1] = {0};         // outgoing dimensions
+ 
+           // Get the original dataspace.
+           dataspace_id = H5Dget_space(dataset_id);
+           if ( dataspace_id < 0 )
+             return HANDLE_H5D_CREATE_ERR ( name2, f->timestep );
+           herr = H5Sget_simple_extent_dims(dataspace_id, dims_in, NULL);
+ 
+           // Extend the dataset
+           dims_out[0] = dims_in[0] + dims[0];
+           herr = H5Dset_extent(dataset_id, dims_out);
+ 
+           // Create the hyperslab
+           filespace_id = H5Dget_space(dataset_id);
+           if ( filespace_id < 0 )
+             return HANDLE_H5D_CREATE_ERR ( name2, f->timestep );
+           herr = H5Sselect_hyperslab(filespace_id, H5S_SELECT_SET,
+                                      dims_in, NULL, dims, NULL);
+ 
+           // Define the memory space
+           dataspace_id = H5Screate_simple(1, dims, NULL);
+           if ( dataspace_id < 0 )
+             return HANDLE_H5D_CREATE_ERR ( name2, f->timestep );
+           
+           if ( herr < 0 )
+             return HANDLE_H5D_CREATE_ERR ( name2, f->timestep );
+         } else {          
+                 dataset_id = H5Dcreate (
+                         f->timegroup,
+                         name2,
+                         type,
+ 			// Use the memshape because it has unlimited bounds
+                         f->memshape, //f->shape,
+ #ifndef H5_USE_16_API
+                         H5P_DEFAULT,
+                         f->dcreate_prop,
+                         H5P_DEFAULT
+ #else
+                         f->dcreate_prop
+ #endif
+                );
+                 if ( dataset_id < 0 )
+                         return HANDLE_H5D_CREATE_ERR ( name2, f->timestep );
+ 
+                 // Create the hyperslab
+                 dataspace_id = f->memshape;
+                 filespace_id = f->diskshape;
+         }
+ 
+ #ifdef PARALLEL_IO
+         herr = _H5Part_start_throttle ( f );
+         if ( herr < 0 ) return herr;
+ #endif
+ 
+         herr = H5Dwrite(dataset_id,
+                         type,
+                         dataspace_id,   // f->memshape,
+                         filespace_id,   // f->diskshape,
+                         f->xfer_prop,
+                         array);
+ 
+ #ifdef PARALLEL_IO
+         herr = _H5Part_end_throttle ( f );
+         if ( herr < 0 ) return herr;
+ #endif
+ 
+         if ( herr < 0 ) return HANDLE_H5D_WRITE_ERR ( name2, f->timestep );
+ 
+         herr = H5Dclose ( dataset_id );
+         if ( herr < 0 ) return HANDLE_H5D_CLOSE_ERR;
+ 
+         f->empty = 0;
+ 
+         return H5PART_SUCCESS;
+ }
+ 
+ h5part_int64_t
+ H5PartAppendDataFloat32 (
+         H5PartFile *f,          /*!< [in] Handle to open file */
+         const char *name,       /*!< [in] Name to associate array with */
+         const h5part_float32_t *array   /*!< [in] Array to commit to disk */
+         ) {
+ 
+         SET_FNAME ( "H5PartWriteDataFloat64" );
+         h5part_int64_t herr;
+ 
+         CHECK_FILEHANDLE ( f );
+         CHECK_WRITABLE_MODE( f );
+         CHECK_TIMEGROUP( f );
+ 
+         herr = _append_data ( f, name, (void*)array, H5T_NATIVE_FLOAT );
+         if ( herr < 0 ) return herr;
+ 
+         return H5PART_SUCCESS;
+ }
+ 
+ h5part_int64_t
+ H5PartAppendDataFloat64 (
+         H5PartFile *f,          /*!< [in] Handle to open file */
+         const char *name,       /*!< [in] Name to associate array with */
+         const h5part_float64_t *array   /*!< [in] Array to commit to disk */
+         ) {
+ 
+         SET_FNAME ( "H5PartWriteDataFloat64" );
+         h5part_int64_t herr;
+ 
+         CHECK_FILEHANDLE ( f );
+         CHECK_WRITABLE_MODE( f );
+         CHECK_TIMEGROUP( f );
+ 
+         herr = _append_data ( f, name, (void*)array, H5T_NATIVE_DOUBLE );
+         if ( herr < 0 ) return herr;
+ 
+         return H5PART_SUCCESS;
+ }
+ 
+ 
+ h5part_int64_t
+ H5PartAppendDataInt32 (
+         H5PartFile *f,          /*!< [in] Handle to open file */
+         const char *name,       /*!< [in] Name to associate array with */
+         const h5part_int32_t *array   /*!< [in] Array to commit to disk */
+         ) {
+ 
+         SET_FNAME ( "H5PartWriteDataInt64" );
+         h5part_int64_t herr;
+ 
+         CHECK_FILEHANDLE ( f );
+         CHECK_WRITABLE_MODE( f );
+         CHECK_TIMEGROUP( f );
+ 
+         herr = _append_data ( f, name, (void*)array, H5T_NATIVE_INT32 );
+         if ( herr < 0 ) return herr;
+ 
+         return H5PART_SUCCESS;
+ }
+ 
+ h5part_int64_t
+ H5PartAppendDataInt64 (
+         H5PartFile *f,          /*!< [in] Handle to open file */
+         const char *name,       /*!< [in] Name to associate array with */
+         const h5part_int64_t *array   /*!< [in] Array to commit to disk */
+         ) {
+ 
+         SET_FNAME ( "H5PartWriteDataInt64" );
+         h5part_int64_t herr;
+ 
+         CHECK_FILEHANDLE ( f );
+         CHECK_WRITABLE_MODE( f );
+         CHECK_TIMEGROUP( f );
+ 
+         herr = _append_data ( f, name, (void*)array, H5T_NATIVE_INT64 );
+         if ( herr < 0 ) return herr;
+ 
+         return H5PART_SUCCESS;
+ }
+ 
+ 
  /********************** reading and writing attribute ************************/
  
  /********************** private functions to handle attributes ***************/

diff -p -U0 H5Part-1.6.6test/testframe.c.orig H5Part-1.6.6/test/testframe.c
--- H5Part-1.6.6/test/testframe.c.orig	2026-01-17 10:48:38.200027000 -0800
+++ H5Part-1.6.6/test/testframe.c	2026-01-17 10:48:23.949333000 -0800
@@ -670 +670 @@ test_open_objects(H5PartFile *file, int
-			H5Oget_info(list[i], &info);
+			H5Oget_info(list[i], &info, H5P_DEFAULT);
EOF

}

function apply_h5part_1_6_6_for_hdf5_2_0_patch
{
    info "Patching H5Part for HDF5 2.0"
    patch -p0 << \EOF
diff -ur H5Part-1.6.6/src/H5Block.c H5Part-1.6.6.patched/src/H5Block.c
--- H5Part-1.6.6/src/H5Block.c	2011-10-30 10:27:11.000000000 -0700
+++ H5Part-1.6.6.patched/src/H5Block.c	2026-02-07 20:41:57.854029000 -0800
@@ -1045,14 +1045,14 @@
 	if ( ! _H5Part_have_group ( b->blockgroup, name ) )
 		return HANDLE_H5PART_NOENT_ERR ( name );
 
-	herr_t herr = H5Gopen ( b->blockgroup, name
+	hid_t gid = H5Gopen ( b->blockgroup, name
 #ifndef H5_USE_16_API
 		, H5P_DEFAULT
 #endif
 		);
-	if ( herr < 0 ) return HANDLE_H5G_OPEN_ERR ( name );
+	if ( gid < 0 ) return HANDLE_H5G_OPEN_ERR ( name );
 
-	b->field_group_id = herr;
+	b->field_group_id = gid;
 
 	return H5PART_SUCCESS;
 }
diff -ur H5Part-1.6.6/src/H5Part.c H5Part-1.6.6.patched/src/H5Part.c
--- H5Part-1.6.6/src/H5Part.c	2026-02-10 19:44:47.903119000 -0800
+++ H5Part-1.6.6.patched/src/H5Part.c	2026-02-06 19:23:38.752988000 -0800
@@ -2297,7 +2297,7 @@
     case H5L_TYPE_HARD: {
 
       H5O_info_t objinfo;
-      if( H5Oget_info_by_name( group_id, member_name, &objinfo, H5P_DEFAULT ) < 0 ) {
+      if( H5Oget_info_by_name( group_id, member_name, &objinfo, H5O_INFO_ALL, H5P_DEFAULT ) < 0 ) {
 	return (herr_t)HANDLE_H5G_GET_OBJINFO_ERR ( member_name );
       }
 
@@ -2347,7 +2347,7 @@
           if ( obj_id < 0 ) {
 	    return (herr_t)HANDLE_H5G_OPEN_ERR ( member_name );
           }
-          else if ( H5Oget_info ( obj_id, &objinfo ) < 0 ) {
+          else if ( H5Oget_info ( obj_id, &objinfo, H5P_DEFAULT ) < 0 ) {
 	    return (herr_t)HANDLE_H5G_GET_OBJINFO_ERR ( member_name );
           }
           else {
@@ -2412,7 +2412,7 @@
 		if ( obj_id < 0 )
 			return (herr_t)HANDLE_H5G_OPEN_ERR ( member_name );
 
-		herr = H5Oget_info ( obj_id, &objinfo );
+		herr = H5Oget_info ( obj_id, &objinfo, H5P_DEFAULT );
 		if ( herr < 0 )
 			return (herr_t)HANDLE_H5G_GET_OBJINFO_ERR ( member_name );
 
diff -ur H5Part-1.6.6/src/H5PartPrivate.h H5Part-1.6.6.patched/src/H5PartPrivate.h
--- H5Part-1.6.6/src/H5PartPrivate.h	2011-09-19 14:19:24.000000000 -0700
+++ H5Part-1.6.6.patched/src/H5PartPrivate.h	2026-02-06 19:19:24.422201000 -0800
@@ -6,7 +6,7 @@
 #define H5_USE_16_API
 #endif
 
-#if H5_VERS_MAJOR == 1 && H5_VERS_MINOR >= 8
+#if H5_VERS_MAJOR == 2 || (H5_VERS_MAJOR == 1 && H5_VERS_MINOR >= 8)
 #define H5PART_HAVE_HDF5_18
 #endif
EOF
}

function apply_h5part_1_6_6_CMakeLists_patch
{
    info "Patching H5Part, adding CMakeLists.txt"
    patch -p0 << \EOF
--- H5Part-1.6.6/CMakeLists.txt.orig	2026-12-21 10:03:12.252802573 -0800
+++ H5Part-1.6.6/CMakeLists.txt	2026-12-21 10:02:58.217883138 -0800
@@ -0,0 +1,58 @@
+cmake_minimum_required(VERSION 3.24)
+
+project(H5Part)
+
+
+option(WITH_HDF5 OFF)
+
+add_library(h5part
+    src/H5Block.c
+    src/H5BlockReadWrite.c
+    src/H5MultiBlock.c
+    src/H5MultiBlockReadWrite.c
+    src/H5Part.c
+    src/H5PartAttrib.c)
+
+
+target_include_directories(h5part PUBLIC src)
+
+if(WITH_HDF5)
+    if(NOT HDF5_DIR )
+        message(ERROR "Please set HDF5_DIR to location of hdf5-config.cake")
+    else()
+       find_package(HDF5 CONFIG PATHS ${HDF5_DIR} NO_DEFAULT_PATH)
+    endif()
+
+    if(TARGET hdf5-shared)
+        target_link_libraries(h5part hdf5-shared)
+    endif()
+
+    if(HDF5_PROVIDES_PARALLEL)
+        if(NOT MPI_COMPILER)
+            message(WARNING "MPI_COMPILER not provided, may not find the correct MPI Package")
+        endif()
+        find_package(MPI COMPONENTS C)
+    endif()
+endif()
+
+install(FILES src/H5Block.h
+              src/H5BlockErrors.h
+              src/H5BlockPrivate.h
+              src/H5BlockReadWrite.h
+              src/H5BlockTypes.h
+              src/H5MultiBlock.h
+              src/H5MultiBlockErrors.h
+              src/H5MultiBlockPrivate.h
+              src/H5MultiBlockReadWrite.h
+              src/H5MultiBlockTypes.h
+              src/H5Part.h
+              src/H5PartAttrib.h
+              src/H5PartErrors.h
+              src/H5PartF.h
+              src/H5PartPrivate.h
+              src/H5PartTypes.h
+              src/Underscore.h
+        DESTINATION include)
+
+install(TARGETS h5part DESTINATION lib)
+
EOF
}
 
function apply_h5part_patch
{
    if [[ ${H5PART_VERSION} == 1.6.6 ]] ; then
        apply_h5part_1_6_6_patch
        if [[ $? != 0 ]] ; then
            return 1
        fi
        apply_h5part_1_6_6_for_hdf5_2_0_patch
        if [[ $? != 0 ]] ; then
            return 1
        fi
        apply_h5part_1_6_6_CMakeLists_patch
        if [[ $? != 0 ]] ; then
            return 1
        fi
    fi

    return 0
}

# ***************************************************************************
#                         Function 8.10, build_h5part
#
# Modifications:
#
#  Mark C. Miller, Tue Oct 28 11:10:36 PDT 2008
#  Added -DH5_USE_16_API to CFLAGS for configuring H5Part. This should be
#  harmless when building H5Part against versions of HDF5 before 1.8 and
#  necessary when building against versions of HDF5 1.8 or later. It tells
#  HDF5 which version of the HDF5 API H5Part was implemented with.
#
#  Gunther H. Weber, Wed Jul 27 14:48:12 PDT 2011
#  Adapted to H5Part 1.6.3 which can correctly build shared libraries, does
#  not require -DH5_USE_16_API in CFLAGS and has a new way to pass path to
#  HDF5.
#
# ***************************************************************************

function build_h5part
{
    #
    # Prepare build dir
    #
    prepare_build_dir $H5PART_BUILD_DIR $H5PART_FILE SHA256 $H5PART_SHA256_CHECKSUM
    untarred_h5part=$?
    if [[ $untarred_h5part == -1 ]] ; then
        warn "Unable to prepare H5Part Build Directory. Giving Up"
        return 1
    fi

    #
    # Apply patches
    #
    apply_h5part_patch
    if [[ $? != 0 ]] ; then
        if [[ $untarred_h5part == 1 ]] ; then
            warn "Giving up on H5part build because the patch failed."
            return 1
        else
            warn "Patch failed, but continuing.  I believe that this script\n" \
                 "tried to apply a patch to an existing directory that had\n" \
                 "already been patched ... that is, the patch is\n" \
                 "failing harmlessly on a second application."
        fi
    fi

    #
    # Apply configure
    #
    info "Configuring H5Part . . ."

    H5PART_BUILD_SUBDIR="${H5PART_BUILD_DIR}/build"
    H5PART_INSTALL_DIR="${VISITDIR}/h5part/${H5PART_VERSION}/${VISITARCH}"

    if [[ ! -d "${H5PART_BUILD_SUBDIR}" ]] ; then
        mkdir "${H5PART_BUILD_SUBDIR}" || error "Unable to create H5PART build directory."
    fi

    cd "${H5PART_BUILD_SUBDIR}" || error "Can't cd to H5PART build dir."

    if [[ "$VISIT_BUILD_MODE" == "Debug" ]]; then
        h5part_cmake_build_type="Debug"
    else
        h5part_cmake_build_type="Release"
    fi

    if [[ "$DO_STATIC_BUILD" == "yes" ]]; then
        h5part_build_shared="OFF"
    else
        h5part_build_shared="ON"
    fi

    # Help CMake find enabled deps in VisIt's prefix.

    cmake_opts=""
    cmake_opts="${cmake_opts} -DCMAKE_INSTALL_PREFIX:PATH=${H5PART_INSTALL_DIR}"
    cmake_opts="${cmake_opts} -DCMAKE_BUILD_TYPE:STRING=${hp5art_cmake_build_type}"
    cmake_opts="${cmake_opts} -DCMAKE_BUILD_WITH_INSTALL_RPATH:BOOL=ON"
    cmake_opts="${cmake_opts} -DCMAKE_C_FLAGS:STRING=\"${CFLAGS} ${C_OPT_FLAGS}\""
    cmake_opts="${cmake_opts} -DBUILD_SHARED_LIBS:BOOL=${h5part_build_shared}"


    if [[ "$DO_HDF5" == "yes" ]] ; then
        cmake_opts="${cmake_opts} -DWITH_HDF5:BOOL=ON"
        cmake_opts="${cmake_opts} -DHDF5_DIR:PATH=$VISITDIR/hdf5/$HDF5_VERSION/$VISITARCH/cmake"
        if [[ "$DO_ZLIB" == "yes" ]] ; then
            # ZLIB_ROOT is not used directly by H5Part. It is used
            # when find_package reads HDF5's .cmake files
            cmake_opts="${cmake_opts} -DZLIB_ROOT:PATH=${VISIT_ZLIB_DIR}"
        fi
        # We build HDF5 with parallel, set MPI_C_COMPILER
        # so that MPI can be found correctly for linking with HDF5
        if [[ "$PAR_COMPILER" != "" ]] ; then
            cmake_opts="${cmake_opts} -DMPI_C_COMPILER:FILEPATH=${PAR_COMPILER}"
        fi
    fi

    info "Configuring H5Part . . . (~2 minutes)"
    if test -e bv_run_cmake.sh ; then
        rm -f bv_run_cmake.sh
    fi
    echo "\"${CMAKE_COMMAND}\"" ${cmake_opts} "../" >> bv_run_cmake.sh
    cat bv_run_cmake.sh
    issue_command bash bv_run_cmake.sh || error "H5Part configuration failed."

    #
    # Build H5Part
    #
    info "Building H5Part . . . (~2 minutes)"

    ${CMAKE_COMMAND} --build . $MAKE_OPT_FLAGS || error "H5Part did not build correctly. Giving up."

    #
    # Install into the VisIt third party location.
    #
    info "Installing H5PART . . ."

    ${CMAKE_COMMAND} --install . || error "H5PART did not install correctly. Giving up."

    cleanup_build_dirs $H5PART_BUILD_DIR

    change_install_dir_perms "$VISITDIR/h5part"

    cd "$START_DIR"
    info "Done with H5Part"
    return 0
}

function bv_h5part_is_enabled
{
    if [[ $DO_H5PART == "yes" ]]; then
        return 1    
    fi
    return 0
}

function bv_h5part_is_installed
{
    check_if_installed "h5part" $H5PART_VERSION
    if [[ $? == 0 ]] ; then
        return 1
    fi
    return 0
}

function bv_h5part_build
{
    cd "$START_DIR"
    if [[ "$DO_H5PART" == "yes" ]] ; then
        check_if_installed "h5part" $H5PART_VERSION
        if [[ $? == 0 ]] ; then
            info "Skipping H5Part build.  H5Part is already installed."
        else
            info "Building H5Part (~1 minutes)"
            build_h5part
            if [[ $? != 0 ]] ; then
                error "Unable to build or install H5Part.  Bailing out."
            fi
            info "Done building H5Part"
        fi
    fi

}
