# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pinned FreeType adaptation: stream CFF subroutines for the Adobe engine.

Own only active interpreter frames, with no font-sized offsets/pointer cache.
All allocations and reads still use the face's FT_Memory/FT_Stream callbacks.
"""


def adapt(files):
    def replace(path, old, new, count=1):
        text = files[path]
        if text.count(old) != count:
            raise RuntimeError(f'FreeType CFF patch precondition: {path}: {old[:80]!r}')
        files[path] = text.replace(old, new)

    load = 'src/cff/cffload.c'
    replace(load, '#define FT_COMPONENT  cffload', '''#define FT_COMPONENT  cffload

/* Aster uses only the Adobe CFF interpreter with streamed subroutines. */
#ifdef CFF_CONFIG_OPTION_OLD_ENGINE
#error Aster streamed CFF requires the Adobe interpreter
#endif''')
    replace(load, 'cff_index_init( &subfont->local_subrs_index, stream, 1, cff2 )',
            'cff_index_init( &subfont->local_subrs_index, stream, 0, cff2 )')
    replace(load, '''
      error = cff_index_get_pointers( &subfont->local_subrs_index,
                                      &subfont->local_subrs, NULL, NULL );
      if ( error )
        goto Exit;''', '')
    replace(load, '''cff_index_init( &font->global_subrs_index,
                                         stream, 1, cff2 )''', '''cff_index_init( &font->global_subrs_index,
                                         stream, 0, cff2 )''', 2)
    replace(load, '''    error = cff_index_get_pointers( &font->global_subrs_index,
                                    &font->global_subrs, NULL, NULL );

    if ( error )
      goto Exit;

''', '')
    # Unlike the general INDEX accessor, subroutines may never read beyond
    # their own INDEX payload. Validate both adjacent offsets and each read.
    accessor = '''
  FT_LOCAL_DEF( FT_Error )
  cff_index_access_subr( CFF_Index  idx,
                         FT_UInt    element,
                         FT_Byte**  bytes,
                         FT_ULong*  length )
  {
    FT_Stream  stream = idx->stream;
    FT_Error   error;
    FT_ULong   first, last, pos;

    *bytes = NULL;
    *length = 0;
    if ( element >= idx->count || !idx->off_size ||
         idx->data_offset > stream->size ||
         idx->data_size > stream->size - idx->data_offset ||
         element > ( FT_ULONG_MAX - idx->hdr_size ) / idx->off_size )
      return FT_THROW( Invalid_Table );
    pos = idx->hdr_size + (FT_ULong)element * idx->off_size;
    if ( idx->start > stream->size || pos > stream->size - idx->start )
      return FT_THROW( Invalid_Table );
    if ( FT_STREAM_SEEK( idx->start + pos ) )
      return error;
    first = cff_index_read_offset( idx, &error );
    if ( error )
      return error;
    last = cff_index_read_offset( idx, &error );
    if ( error )
      return error;
    if ( !first || last < first || last - 1 > idx->data_size )
      return FT_THROW( Invalid_Table );
    if ( first == last )
      return FT_Err_Ok;
    if ( FT_STREAM_SEEK( idx->data_offset + first - 1 ) ||
         FT_FRAME_EXTRACT( last - first, *bytes ) )
      return error;
    *length = last - first;
    return FT_Err_Ok;
  }

'''
    replace(load, '  FT_LOCAL_DEF( void )\n  cff_index_forget_element(',
            accessor + '  FT_LOCAL_DEF( void )\n  cff_index_forget_element(')
    replace('src/cff/cffload.h', '  FT_LOCAL( void )\n  cff_index_forget_element(', '''  FT_LOCAL( FT_Error )
  cff_index_access_subr( CFF_Index  idx,
                         FT_UInt    element,
                         FT_Byte**  bytes,
                         FT_ULong*  length );

  FT_LOCAL( void )
  cff_index_forget_element(''')
    service = 'include/freetype/internal/services/svcfftl.h'
    replace(service, '  FT_DEFINE_SERVICE( CFFLoad )', '''  typedef FT_Error
  (*FT_Access_Subr_Func)( CFF_Index, FT_UInt, FT_Byte**, FT_ULong* );

  FT_DEFINE_SERVICE( CFFLoad )''')
    replace(service, '    FT_Blend_Build_Vector_Func     blend_build_vector;',
            '    FT_Blend_Build_Vector_Func     blend_build_vector;\n    FT_Access_Subr_Func             access_subr;')
    replace(service, 'blend_build_vector_ )', 'blend_build_vector_,     \\\n                                      access_subr_ )')
    replace(service, '    blend_build_vector_                                        \\',
            '    blend_build_vector_,                                       \\\n    access_subr_                                               \\')
    replace('src/cff/cffdrivr.c', '''    cff_blend_build_vector      /* FT_Blend_Build_Vector_Func    blend_build_vector    */''',
            '''    cff_blend_build_vector,     /* FT_Blend_Build_Vector_Func    blend_build_vector    */
    cff_index_access_subr       /* Aster streamed subroutine accessor */''')
    replace('src/psaux/psread.h', '    const FT_Byte*  ptr;', '''    const FT_Byte*  ptr;
    /* Owned only for a streamed CFF subroutine; top-level/seac/Type1
     * buffers keep their existing caller-owned lifetime. */
    FT_Stream      subr_stream;
    FT_Byte*       subr_bytes;''')
    ft = 'src/psaux/psft.c'
    replace(ft, '#include <freetype/internal/ftdebug.h>', '#include <freetype/internal/ftdebug.h>\n#include <freetype/internal/ftstream.h>')
    helper = '''
  FT_LOCAL_DEF( void )
  cf2_releaseSubrBuffer( CF2_Buffer  buf )
  {
    if ( buf->subr_stream )
      FT_Stream_ReleaseFrame( buf->subr_stream, &buf->subr_bytes );
    buf->subr_stream = NULL;
  }

  static FT_Error
  cf2_initSubrBuffer( PS_Decoder*  decoder,
                      CFF_Index    idx,
                      FT_UInt      number,
                      CF2_Buffer   buf )
  {
    FT_Service_CFFLoad service = (FT_Service_CFFLoad)decoder->cff->cffload;
    FT_ULong length = 0;
    FT_Error error;

    FT_ZERO( buf );
    error = service->access_subr( idx, number, &buf->subr_bytes, &length );
    if ( error )
      return error;
    buf->subr_stream = idx->stream;
    /* Empty programs still need a valid range for pointer comparisons. */
    {
      static const FT_Byte empty = 0;
      buf->start = buf->ptr = length ? buf->subr_bytes : &empty;
    }
    buf->end = FT_OFFSET( buf->start, length );
    return FT_Err_Ok;
  }

'''
    replace(ft, '  /* convert unbiased subroutine index to `CF2_Buffer\' and */',
            helper + '  /* convert unbiased subroutine index to `CF2_Buffer\' and */')
    replace(ft, '''    FT_ASSERT( decoder->globals );

    buf->start =
    buf->ptr   = decoder->globals[idx];
    buf->end   = decoder->globals[idx + 1];

    return FALSE;      /* success */''', '''    return cf2_initSubrBuffer( decoder,
                               &decoder->cff->global_subrs_index,
                               idx, buf );''')
    replace(ft, '''    FT_ASSERT( decoder->locals );''', '''    if ( !decoder->builder.is_t1 )
      return cf2_initSubrBuffer( decoder,
                                 &decoder->current_subfont->local_subrs_index,
                                 idx, buf );

    FT_ASSERT( decoder->locals );''')
    replace(ft, '      return TRUE;     /* error */',
            '      return FT_THROW( Invalid_Glyph_Format );', 2)
    for kind in ('globals', 'locals'):
        replace(ft, f'(CF2_UInt)( subrNum + decoder->{kind}_bias )',
                f'(CF2_UInt)subrNum + (CF2_UInt)decoder->{kind}_bias')
    replace('src/psaux/psft.h', '  FT_LOCAL( CF2_Int )\n  cf2_initGlobalRegionBuffer(',
            '''  FT_LOCAL( void )
  cf2_releaseSubrBuffer( CF2_Buffer  buf );

  FT_LOCAL( CF2_Int )
  cf2_initGlobalRegionBuffer(''')
    interp = 'src/psaux/psintrp.c'
    for region in ('Global', 'Local'):
        spaces = '                                             ' if region == 'Global' else '                                            '
        replace(interp, f'''            if ( cf2_init{region}RegionBuffer( decoder,
{spaces}subrNum,
{spaces}charstring ) )
            {{
              lastError = FT_THROW( Invalid_Glyph_Format );''',
                f'''            lastError = cf2_init{region}RegionBuffer( decoder,
                                                       subrNum, charstring );
            if ( lastError )
            {{''')
    replace(interp, '''        /* restore position in previous charstring */
        charstring =''', '''        cf2_releaseSubrBuffer( charstring );
        /* restore position in previous charstring */
        charstring =''')
    replace(interp, '''            /* restore position in previous charstring */
            charstring =''', '''            cf2_releaseSubrBuffer( charstring );
            /* restore position in previous charstring */
            charstring =''')
    replace(interp, '    cf2_arrstack_finalize( &subrStack );', '''    /* ENDCHAR and errors may leave active nested subroutines. The top
     * charstring belongs to the caller and must never be released here. */
    while ( charstringIndex > 0 )
    {
      CF2_Buffer active = (CF2_Buffer)cf2_arrstack_getPointer(
                            &subrStack, (size_t)charstringIndex-- );
      cf2_releaseSubrBuffer( active );
    }
    cf2_arrstack_finalize( &subrStack );''')


PATHS = ('src/cff/cffload.c', 'src/cff/cffload.h', 'src/cff/cffdrivr.c',
         'include/freetype/internal/services/svcfftl.h', 'src/psaux/psread.h',
         'src/psaux/psft.c', 'src/psaux/psft.h', 'src/psaux/psintrp.c')
