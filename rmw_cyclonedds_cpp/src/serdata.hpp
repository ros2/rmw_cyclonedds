// Copyright 2019 ADLINK Technology
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#ifndef SERDATA_HPP_
#define SERDATA_HPP_

#include <array>
#include <memory>
#include <string>
#include <mutex>

#include "CdrSerializer.hpp"
#include "TypeInfo.hpp"
#include "bytewise.hpp"
#include "dds/dds.h"
#include "dds/ddsi/ddsi_serdata.h"
#include "cdds_version.hpp"
#if CDDS_VERSION > CDDS_VERSION_0_10
#include "dds/ddsc/dds_psmx.h"
#endif

#if CDDS_VERSION == CDDS_VERSION_0_10 && defined DDS_HAS_SHM
extern "C" {
#include "dds/ddsi/ddsi_shm_transport.h"
}
#endif

struct sertype_rmw : ddsi_sertype
{
  bool is_request_header;
  rmw_cyclonedds_cpp::TypeInfo type_info;
  std::unique_ptr<const rmw_cyclonedds_cpp::CdrSerializer> serializer;
  bool is_fixed;
  std::mutex serialize_lock;
#if DDS_HAS_TYPELIB
  // Stay empty unless the dynamic type registration succeeds, see dynamic_type_register().
  struct dds_type_meta_ser type_information {nullptr, 0};
  struct dds_type_meta_ser type_mapping {nullptr, 0};
#endif
};

class serdata_rmw : public ddsi_serdata
{
protected:
  size_t m_size {0};
  /* first two bytes of data is CDR encoding
     second two bytes are encoding options */
  std::unique_ptr<byte[]> m_data {nullptr};
  size_t m_keysize {0};
  std::unique_ptr<byte[]> m_key {nullptr};

public:
  serdata_rmw(const ddsi_sertype * type, ddsi_serdata_kind kind);
  void resize(size_t requested_size);
  /// Reduce the size after writing less data than requested, keeps the contents
  void shrink(size_t actual_size);
  size_t size() const {return m_size;}
  void * data() const {return m_data.get();}
  size_t keysize() const {return m_keysize;}
  void * key() const {return m_key.get();}
  void set_key(size_t keysize, std::unique_ptr<byte[]> & key);
  void set_key(size_t size, const void * key);
};

/// Create the serializer selected at build time
/**
 * Throws an exception derived from std::exception if the required type support is missing.
 */
std::unique_ptr<const rmw_cyclonedds_cpp::CdrSerializer> make_cdr_serializer(
  const rosidl_message_type_support_t * type_supports,
  rmw_cyclonedds_cpp::SampleOrRequest variant);

/// Returns nullptr and sets the RMW error on failure
struct sertype_rmw * create_sertype(
  const std::string type_name,
  bool is_request_header,
  const rosidl_message_type_support_t * type_supports);

struct ddsi_serdata * serdata_rmw_from_serialized_message(
  const struct ddsi_sertype * typecmn,
  enum ddsi_serdata_kind kind,
  const void * raw, size_t size);

#if CDDS_VERSION > CDDS_VERSION_0_10
/// The encoding header of serialized data in a PSMX loan, there it is not part of the payload
std::array<unsigned char, 4> serdata_rmw_psmx_cdr_header(const struct dds_psmx_metadata * md);
#endif

void create_msg_dds_dynamic_type(
  const char * type_support_identifier,
  const void * untyped_members, dds_entity_t dds_ppant, struct sertype_rmw * st);

void create_req_dds_dynamic_type(
  const char * type_support_identifier,
  const void * untyped_members, dds_entity_t dds_ppant, struct sertype_rmw * st);

void create_res_dds_dynamic_type(
  const char * type_support_identifier,
  const void * untyped_members, dds_entity_t dds_ppant, struct sertype_rmw * st);

#endif  // SERDATA_HPP_
