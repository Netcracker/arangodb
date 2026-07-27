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

#include "RestIResearchHandler.h"

#include "ApplicationFeatures/ApplicationServer.h"
#include "Basics/StringUtils.h"
#include "Basics/VelocyPackHelper.h"
#include "IResearch/IResearchFeature.h"
#include "IResearch/IResearchDataStore.h"
#include "IResearch/IResearchInvertedIndex.h"
#include "IResearch/IResearchRocksDBInvertedIndex.h"
#include "Logger/LogMacros.h"
#include "VocBase/LogicalCollection.h"
#include "VocBase/vocbase.h"
#include "VocBase/Methods/Collections.h"
#include "StorageEngine/PhysicalCollection.h"
#include "Transaction/IndexesSnapshot.h"
#include "IResearch/IResearchDataStore.h"

#include <velocypack/Builder.h>
#include <velocypack/Value.h>

using namespace arangodb;
using namespace arangodb::basics;
using namespace arangodb::rest;

namespace arangodb {
namespace iresearch {

RestIResearchHandler::RestIResearchHandler(
    application_features::ApplicationServer& server, GeneralRequest* request,
    GeneralResponse* response)
    : RestVocbaseBaseHandler(server, request, response) {}

std::shared_ptr<iresearch::IResearchDataStore>
RestIResearchHandler::getIResearchDatastore() {
  std::shared_ptr<iresearch::IResearchDataStore> datastorePtr;

  auto processCollection = [&](std::shared_ptr<LogicalCollection> const& coll) {
    //  Check if we already found the IResearchDatastore
    if (datastorePtr) {
      return;
    }

    const IndexesSnapshot& idxSnapshot =
        coll->getPhysical()->getIndexesSnapshot();
    auto idxs = idxSnapshot.getIndexes();

    for (size_t i = 0; !datastorePtr && i < idxs.size(); i++) {
      const auto& idx = idxs[i];

      if (!idx || (Index::TRI_IDX_TYPE_IRESEARCH_LINK != idx->type() &&
                   Index::TRI_IDX_TYPE_INVERTED_INDEX != idx->type())) {
        continue;  // not an IResearchDataStore
      }

      // TODO(MBkkt) find a better way to retrieve an IResearchDataStore
      //  cannot use downCast since Index is not related to IResearchDataStore
      datastorePtr =
          std::dynamic_pointer_cast<iresearch::IResearchDataStore>(idx);
    }
  };

  methods::Collections::enumerate(&_vocbase, processCollection);
  return datastorePtr;
}

RestStatus RestIResearchHandler::execute() {
  if (!_request) {
    generateError(rest::ResponseCode::BAD, TRI_ERROR_HTTP_BAD_PARAMETER);
    return RestStatus::DONE;
  }

  try {
    auto dataStore = getIResearchDatastore();
    if (!dataStore) {
      //  Looks like no inverted index or views exist
      generateOk(rest::ResponseCode::OK, VPackSlice::trueSlice());
      return RestStatus::DONE;
    }

    auto stats = dataStore->datastoreStats();
    VPackBuilder builder;
    IResearchDataStore::toVelocyPack(stats, builder);
    generateResult(rest::ResponseCode::OK, builder.slice());

  } catch (std::exception const& ex) {
    generateError(rest::ResponseCode::SERVER_ERROR, TRI_ERROR_INTERNAL,
                  ex.what());
  }

  return RestStatus::DONE;
}

void RestIResearchHandler::getStats() {
  auto& feature = getIResearchFeature();

  VPackBuilder builder;
  builder.openObject();

  // Thread group statistics
  builder.add("threadGroups", VPackValue(VPackValueType::Object));
  for (size_t i = 0; i < 2; ++i) {
    auto group = static_cast<ThreadGroup>(i);
    auto [running, queued, total] = feature.stats(group);
    auto [limit, maxQueued] = feature.limits(group);

    builder.add(std::to_string(i), VPackValue(VPackValueType::Object));
    builder.add("running", VPackValue(running));
    builder.add("queued", VPackValue(queued));
    builder.add("total", VPackValue(total));
    builder.add("limit", VPackValue(limit));
    builder.add("maxQueued", VPackValue(maxQueued));
    builder.close();
  }
  builder.close();

  // Other feature stats
  builder.add("failQueriesOnOutOfSync",
              VPackValue(feature.failQueriesOnOutOfSync()));
  builder.add("defaultParallelism", VPackValue(feature.defaultParallelism()));

#ifdef USE_ENTERPRISE
  // builder.add("columnsCacheUsage",
  // VPackValue(feature.getCachedColumnsManager().cached()));
  builder.add("columnsCacheOnlyLeaders",
              VPackValue(feature.columnsCacheOnlyLeaders()));
#endif

  builder.close();

  generateResult(rest::ResponseCode::OK, builder.slice());
}

void RestIResearchHandler::getThreads() {
  // auto& feature = getIResearchFeature();
  // auto& pool = feature.getSearchPool();

  // VPackBuilder builder;
  // builder.openObject();

  // // Search execution pool stats
  // auto stats = pool.stats();
  // builder.add("searchPool", VPackValue(VPackValueType::Object));
  // builder.add("running", VPackValue(stats.running));
  // builder.add("queued", VPackValue(stats.queued));
  // builder.add("total", VPackValue(stats.total));
  // builder.close();

  // builder.close();

  // generateResult(rest::ResponseCode::OK, builder.slice());
}

void RestIResearchHandler::getDataStoreStats(std::string const& collection,
                                             std::string const& index) {
  auto* dataStore = findDataStore(collection, index);
  if (!dataStore) {
    return;  // error already generated
  }

  auto stats = dataStore->stats();

  VPackBuilder builder;
  builder.openObject();

  builder.add("docsCount", VPackValue(stats.numDocs));
  builder.add("liveDocsCount", VPackValue(stats.numLiveDocs));
  builder.add("numPrimaryDocs", VPackValue(stats.numPrimaryDocs));
  builder.add("numSegments", VPackValue(stats.numSegments));
  builder.add("numFiles", VPackValue(stats.numFiles));
  builder.add("indexSize", VPackValue(stats.indexSize));

  builder.add("outOfSync", VPackValue(dataStore->isOutOfSync()));
  builder.add("recoveryTickLow", VPackValue(dataStore->recoveryTickLow()));
  builder.add("recoveryTickHigh", VPackValue(dataStore->recoveryTickHigh()));

  builder.close();

  generateResult(rest::ResponseCode::OK, builder.slice());
}

IResearchFeature& RestIResearchHandler::getIResearchFeature() {
  return server().getFeature<IResearchFeature>();
}

IResearchDataStore* RestIResearchHandler::findDataStore(
    std::string const& collectionName, std::string const& indexName) {
  // Find the collection
  auto collection = _vocbase.lookupCollection(collectionName);
  if (!collection) {
    generateError(rest::ResponseCode::NOT_FOUND,
                  TRI_ERROR_ARANGO_DATA_SOURCE_NOT_FOUND,
                  "collection not found: " + collectionName);
    return nullptr;
  }

  // Check permissions
  if (!ExecContext::current().canUseCollection(_vocbase.name(), collectionName,
                                               auth::Level::RO)) {
    generateError(rest::ResponseCode::FORBIDDEN, TRI_ERROR_FORBIDDEN,
                  "insufficient permissions for collection: " + collectionName);
    return nullptr;
  }

  // Find the index
  std::shared_ptr<Index> idx;

  // // Try to find by name first
  // for (auto const& index : collection->getPhysical()->getReadyIndexes()) {
  //   if (index->name() == indexName) {
  //     idx = index;
  //     break;
  //   }
  // }

  // If not found by name, try by ID
  if (!idx) {
    try {
      IndexId id{StringUtils::uint64(indexName)};
      idx = collection->lookupIndex(id);
    } catch (...) {
      // ignore conversion errors
    }
  }

  if (!idx) {
    generateError(rest::ResponseCode::NOT_FOUND,
                  TRI_ERROR_ARANGO_INDEX_NOT_FOUND,
                  "index not found: " + indexName);
    return nullptr;
  }

  // Check if it's an IResearch index
  IResearchDataStore* dataStore = nullptr;

  if (idx->type() == Index::TRI_IDX_TYPE_INVERTED_INDEX) {
    // Try to cast to IResearch inverted index
    if (auto invertedIdx =
            std::dynamic_pointer_cast<IResearchInvertedIndex>(idx)) {
      dataStore = invertedIdx.get();
    } else if (auto rocksDBIdx =
                   std::dynamic_pointer_cast<IResearchRocksDBInvertedIndex>(
                       idx)) {
      dataStore = rocksDBIdx.get();
    }
  }

  if (!dataStore) {
    generateError(rest::ResponseCode::BAD, TRI_ERROR_BAD_PARAMETER,
                  "index is not an IResearch index: " + indexName);
    return nullptr;
  }

  return dataStore;
}

}  // namespace iresearch
}  // namespace arangodb
