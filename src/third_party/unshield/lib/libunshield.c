#define _BSD_SOURCE 1
#define _DEFAULT_SOURCE 1
#include "internal.h"
#include "log.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/**
  Create filename pattern used by unshield_fopen_for_reading()
 */
static bool unshield_create_filename_pattern(Unshield* unshield, const char* filename)/*{{{*/
{
  /* 
     TODO
     Correct his function so that it handles filenames with more than one dot ('.')! 
   */
  
  if (unshield && filename)
  {
    char pattern[256];
    char* prefix = strdup(filename);
    char* p = unshield_get_last_path_separator(prefix);
    if (!p)
      p = prefix;

    for (; *p != '\0'; p++)
    {
      if ('.' == *p || isdigit(*p))
      {
        *p = '\0';
        break;
      }
    }

    snprintf(pattern, sizeof(pattern), "%s%%i.%%s", prefix);
    free(prefix);

    FREE(unshield->filename_pattern);
    unshield->filename_pattern = strdup(pattern);
    return true;
  }
  else
    return false;
}/*}}}*/

static bool unshield_get_common_header(Header* header)
{
  uint8_t* p = header->data;
  return unshield_read_common_header(&p, &header->common);
}

static bool unshield_get_cab_descriptor(Header* header)
{  
  if (header->common.cab_descriptor_size)
  {
    uint8_t* p = header->data + header->common.cab_descriptor_offset;
    int i;

    p += 0xc;
    header->cab.file_table_offset   = READ_UINT32(p); p += 4;
    p += 4;
    header->cab.file_table_size     = READ_UINT32(p); p += 4;
    header->cab.file_table_size2    = READ_UINT32(p); p += 4;
    header->cab.directory_count     = READ_UINT32(p); p += 4;
    p += 8;
    header->cab.file_count          = READ_UINT32(p); p += 4;
    header->cab.file_table_offset2  = READ_UINT32(p); p += 4;

    UNSHIELD_ASSERT((p - (header->data + header->common.cab_descriptor_offset)) == 0x30);

    if (header->cab.file_table_size != header->cab.file_table_size2)
      unshield_warning("File table sizes do not match");

    unshield_trace("Cabinet descriptor: %08x %08x %08x %08x",
        header->cab.file_table_offset,
        header->cab.file_table_size,
        header->cab.file_table_size2,
        header->cab.file_table_offset2
        );

    unshield_trace("Directory count: %i", header->cab.directory_count);
    unshield_trace("File count: %i", header->cab.file_count);

    p += 0xe;

    for (i = 0; i < MAX_FILE_GROUP_COUNT; i++)
    {
      header->cab.file_group_offsets[i] = READ_UINT32(p); p += 4;
    }

    for (i = 0; i < MAX_COMPONENT_COUNT; i++)
    {
      header->cab.component_offsets[i] = READ_UINT32(p); p += 4;
    }

    return true;
  }
  else
  {
    unshield_error("No CAB descriptor available!");
    return false;
  }
}

static bool unshield_get_file_table(Header* header)
{
  uint64_t start = (uint64_t)header->common.cab_descriptor_offset +
                   (uint64_t)header->cab.file_table_offset;
  uint64_t count = (uint64_t)header->cab.directory_count +
                   (uint64_t)header->cab.file_count;
  uint64_t bytes = count * (uint64_t)sizeof(uint32_t);
  uint8_t* p;
  uint64_t i;

  if (count == 0)
  {
    unshield_error("File table is empty");
    return false;
  }

  if (start > header->size || bytes > (uint64_t)header->size - start)
  {
    unshield_error("File table (offset %lu, %lu bytes) is out of bounds "
        "for header of %lu bytes",
        (unsigned long)start, (unsigned long)bytes,
        (unsigned long)header->size);
    return false;
  }

  p = header->data + start;

  header->file_table = calloc(count, sizeof(uint32_t));
  if (!header->file_table)
  {
    unshield_error("Failed to allocate file table");
    return false;
  }

  for (i = 0; i < count; i++)
  {
    header->file_table[i] = READ_UINT32(p); p += 4;
  }
  
  return true;
}  

static bool unshield_header_get_file_groups(Header* header)/*{{{*/
{
  int count = 0;
  int i;
	int available = 16;

	header->file_groups = malloc(available * sizeof(UnshieldFileGroup*));

  for (i = 0; i < MAX_FILE_GROUP_COUNT; i++)
  {
    if (header->cab.file_group_offsets[i])
    {
      OffsetList list;

      list.next_offset = header->cab.file_group_offsets[i];

      while (list.next_offset)
      {
        uint8_t* p = unshield_header_get_buffer(header, list.next_offset);

        list.name_offset       = READ_UINT32(p); p += 4;
				list.descriptor_offset = READ_UINT32(p); p += 4;
				list.next_offset       = READ_UINT32(p); p += 4;

				if (count == available)
				{
					available <<= 1;
					header->file_groups = realloc(header->file_groups, available * sizeof(UnshieldFileGroup*));
				}

				header->file_groups[count++] = unshield_file_group_new(header, list.descriptor_offset);
			}
    }
  }

  header->file_group_count = count;

  return true;
}  /*}}}*/

/**
  Read the header file: the .hdr beside the first cabinet. Only cabinets of
  InstallShield 6 to 15 with a separate header are read (the layout GTA2's
  installer uses); others fail to open.
 */
static bool unshield_read_headers(Unshield* unshield)/*{{{*/
{
  const int i = 1;
  FILE* file = unshield_fopen_for_reading(unshield, i, HEADER_SUFFIX);

  if (file)
  {
    size_t bytes_read;
    Header* header = NEW1(Header);
    header->index = i;

    header->size = FSIZE(unshield, file);
    if (header->size < 4)
    {
      unshield_error("Header file %i too small", i);
      FCLOSE(unshield, file);
      goto error;
    }

    header->data = malloc(header->size);
    if (!header->data)
    {
      unshield_error("Failed to allocate memory for header file %i", i);
      FCLOSE(unshield, file);
      goto error;
    }

    bytes_read = unshield_fread(unshield, header->data, 1, header->size, file);
    FCLOSE(unshield, file);

    if (bytes_read != header->size)
    {
      unshield_error("Failed to read from header file %i. Expected = %i, read = %i", 
          i, header->size, bytes_read);
      goto error;
    }

    if (!unshield_get_common_header(header))
    {
      unshield_error("Failed to read common header from header file %i", i);
      goto error;
    }

    if (header->common.version >> 24 == 1)
    {
      header->major_version = (header->common.version >> 12) & 0xf;
    }

    if (header->major_version < 6)
    {
      unshield_error("Unsupported InstallShield version 0x%08x",
          header->common.version);
      goto error;
    }

    unshield_trace("Version 0x%08x handled as major version %i", 
        header->common.version,
        header->major_version);

    if (!unshield_get_cab_descriptor(header))
    {
      unshield_error("Failed to read CAB descriptor from header file %i", i);
      goto error;
    }

    if (!unshield_get_file_table(header))
    {
      unshield_error("Failed to read file table from header file %i", i);
      goto error;
    }

    if (!unshield_header_get_file_groups(header))
    {
      unshield_error("Failed to read file groups from header file %i", i);
      goto error;
    }

    unshield->header_list = header;
    return true;

error:
    if (header)
      FREE(header->data);
    FREE(header);
  }
  else
    unshield_error("Could not open .hdr file %i", i);

  return false;
}/*}}}*/

Unshield* unshield_open(const char* filename)/*{{{*/
{
  Unshield* unshield = NEW1(Unshield);
  if (!unshield)
  {
    unshield_error("Failed to allocate memory for Unshield structure");
    goto error;
  }

  if (!unshield_create_filename_pattern(unshield, filename))
  {
    unshield_error("Failed to create filename pattern");
    goto error;
  }

  if (!unshield_read_headers(unshield))
  {
    unshield_error("Failed to read header files");
    goto error;
  }

  return unshield;

error:
  unshield_close(unshield);
  return NULL;
}/*}}}*/

void unshield_close(Unshield* unshield)/*{{{*/
{
  if (unshield)
  {
    Header* header;

    for(header = unshield->header_list; header; )
    {
      Header* next = header->next;
      int i;

			if (header->file_groups)
			{
				for (i = 0; i < header->file_group_count; i++)
					unshield_file_group_destroy(header->file_groups[i]);
				free(header->file_groups);
			}

      if (header->file_descriptors)
      {
        for (i = 0; i < (int)header->cab.file_count; i++)
          FREE(header->file_descriptors[i]);
        free(header->file_descriptors);
      }

      FREE(header->file_table);
      
      FREE(header->data);
      FREE(header);

      header = next;
    }

    FREE(unshield->filename_pattern);
    free(unshield);
  }
}/*}}}*/

