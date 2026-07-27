////////////////////////////////////////////////////////////////////////////////
/// DISCLAIMER
///
/// Copyright 2014-2024 ArangoDB GmbH, Cologne, Germany
/// Copyright 2004-2014 triAGENS GmbH, Cologne, Germany
///
/// Licensed under the Business Source License 1.1 (the "License");
/// you may not use this file except in compliance with the License.
/// You may obtain a copy of the License at
///
///     https://github.com/arangodb/arangodb/blob/devel/LICENSE
///
/// Unless required by applicable law or agreed to in writing, software
/// distributed under the License is distributed on an "AS IS" BASIS,
/// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
/// See the License for the specific language governing permissions and
/// limitations under the License.
///
/// Copyright holder is ArangoDB GmbH, Cologne, Germany
///
/// @author Koushal Kawade
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "RestHandler/RestVocbaseBaseHandler.h"
#include "RestServer/ArangodServer.h"
#include "IResearch/IResearchDataStore.h"

namespace arangodb {
namespace iresearch {

class IResearchFeature;

////////////////////////////////////////////////////////////////////////////////
/// @brief REST handler for accessing internal IResearch functionality
///
/// This handler provides access to internal IResearch operations and statistics
/// that are not available through the standard ArangoDB APIs.
///
/// Endpoints:
/// GET /_api/iresearch/stats - Get IResearch feature statistics
/// GET /_api/iresearch/threads - Get thread pool information
/// GET /_api/iresearch/datastore/<collection>/<index> - Get data store stats
/// POST /_api/iresearch/datastore/<collection>/<index>/commit - Force commit
/// POST /_api/iresearch/datastore/<collection>/<index>/consolidate - Force
/// consolidation
////////////////////////////////////////////////////////////////////////////////
class RestIResearchHandler : public RestVocbaseBaseHandler {
 public:
  RestIResearchHandler(application_features::ApplicationServer& server,
                       GeneralRequest* request, GeneralResponse* response);

  virtual RestStatus execute() override;

  virtual RequestLane lane() const override { return RequestLane::CLIENT_SLOW; }

  virtual char const* name() const override { return "RestIResearchHandler"; }

 private:
  /// @brief Get general IResearch feature statistics
  void getStats();

  /// @brief Get thread pool information
  void getThreads();

  /// @brief Get data store statistics for a specific index
  void getDataStoreStats(std::string const& collection,
                         std::string const& index);

 private:
  std::shared_ptr<iresearch::IResearchDataStore> getIResearchDatastore();

  /// @brief Get IResearch feature reference
  IResearchFeature& getIResearchFeature();

  /// @brief Find and validate data store for collection/index
  class IResearchDataStore* findDataStore(std::string const& collection,
                                          std::string const& index);
};

}  // namespace iresearch
}  // namespace arangodb
