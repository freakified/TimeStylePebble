const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '..', 'src', 'pkjs', 'weather.js'), 'utf8');

function harness() {
  const storage = { disable_weather: 'no', disable_sun: 'yes' };
  const locations = [];
  const fetches = [];
  const sends = [];
  const timers = [];
  const requests = [];
  const logs = [];
  let now = 1000000;
  const context = {
    module: { exports: {} },
    console: { log(message) { logs.push(message); } },
    Date: { now() { return now; } },
    Math,
    window: {
      localStorage: {
        getItem(key) { return storage[key] || null; },
        setItem(key, value) { storage[key] = value; }
      }
    },
    require(name) {
      if (name === './location') {
        return { getPosition(success, failure) { locations.push({ success, failure }); } };
      }
      if (name === './suncalc') return {};
      if (name === './weather_openmeteo') {
        return { getWeatherFromCoords(position) { fetches.push(position); } };
      }
      throw new Error('Unexpected module: ' + name);
    },
    setTimeout(callback) { timers.push(callback); return callback; },
    clearTimeout(callback) {
      const index = timers.indexOf(callback);
      if (index >= 0) timers.splice(index, 1);
    },
    Pebble: {
      sendAppMessage(payload, success, failure) {
        sends.push({ payload: JSON.parse(JSON.stringify(payload)), success, failure });
      }
    },
    XMLHttpRequest: function () {
      requests.push(this);
      this.open = function () {};
      this.send = function () {};
      this.abort = function () { this.aborted = true; this.onerror(); };
    }
  };
  vm.createContext(context);
  vm.runInContext(source, context);
  return {
    api: context.module.exports, storage, locations, fetches, sends, timers, requests, logs,
    advance() { now += 30 * 60 * 1000; },
    locate() { locations.shift().success({ coords: { latitude: 1, longitude: 2 } }); }
  };
}

test('overlapping requests share a single location lookup and provider fetch', () => {
  const h = harness();
  h.api.updateWeather();
  h.api.updateWeather();
  assert.equal(h.locations.length, 1);
  h.locate();
  assert.equal(h.fetches.length, 1);
  h.api.sendWeatherToPebble({ WeatherUVIndex: 6 });
  h.sends[0].success();
  h.api.updateWeather();
  assert.equal(h.locations.length, 0);
});

test('Bluetooth failure retries the same payload without refetching', () => {
  const h = harness();
  h.api.updateWeather();
  h.locate();
  h.api.sendWeatherToPebble({ WeatherUVIndex: 6 });
  h.sends[0].failure();
  h.api.updateWeather();
  h.timers.shift()();
  assert.equal(h.fetches.length, 1);
  assert.equal(h.locations.length, 0);
  assert.deepEqual(h.sends[1].payload, h.sends[0].payload);
  assert.equal(h.storage.weather_last_fetch, undefined);
  h.sends[1].success();
  assert.equal(h.storage.weather_last_fetch, '1000000');
});

test('unchanged weather is not transmitted, but its freshness is recorded', () => {
  const h = harness();
  const payload = { WeatherUVIndex: 6, WeatherForecastHighTemp: 24 };
  h.api.updateWeather();
  h.locate();
  h.api.sendWeatherToPebble(payload);
  h.sends[0].success();
  h.advance();
  h.api.updateWeather();
  h.locate();
  h.api.sendWeatherToPebble(payload);
  assert.equal(h.sends.length, 1);
  assert.equal(h.storage.weather_last_fetch, '2800000');
  h.advance();
  h.api.updateWeather();
  h.locate();
  h.api.sendWeatherToPebble({ WeatherUVIndex: 7, WeatherForecastHighTemp: 24 });
  assert.deepEqual(h.sends[1].payload, { WeatherUVIndex: 7 });
});

test('forced settings refresh supersedes an in-flight fetch and sends a full payload', () => {
  const h = harness();
  h.api.updateWeather();
  h.locate();
  h.api.updateWeather(true);
  h.api.updateWeather(true);
  h.api.sendWeatherToPebble({ WeatherUVIndex: 3 });
  assert.equal(h.sends.length, 0);
  assert.equal(h.locations.length, 1);
  h.locate();
  h.api.sendWeatherToPebble({ WeatherUVIndex: 6 });
  h.sends[0].success();
  h.api.updateWeather(true);
  h.locate();
  h.api.sendWeatherToPebble({ WeatherUVIndex: 6 });
  assert.deepEqual(h.sends[1].payload, { WeatherUVIndex: 6 });
});

test('delivery retries stop after three retries and release the request guard', () => {
  const h = harness();
  h.api.updateWeather();
  h.locate();
  h.api.sendWeatherToPebble({ WeatherUVIndex: 6 });
  for (let i = 0; i < 3; ++i) {
    h.sends[i].failure();
    h.timers.shift()();
  }
  h.sends[3].failure();
  assert.equal(h.timers.length, 0);
  assert.equal(h.fetches.length, 1);
  h.api.updateWeather();
  assert.equal(h.locations.length, 1);
  assert.ok(h.logs.some(message => message.includes('giving up')));
});

test('failed provider requests retry fetching, not delivery', () => {
  const h = harness();
  h.api.updateWeather();
  h.locate();
  h.api.retryAfterFailure('Weather request');
  h.timers.shift()();
  h.locate();
  assert.equal(h.fetches.length, 2);
  assert.equal(h.sends.length, 0);
});

test('disabling weather during a request cancels the superseded result', () => {
  const h = harness();
  h.api.updateWeather();
  h.storage.disable_weather = 'yes';
  h.api.updateWeather(true);
  h.locate();
  assert.equal(h.fetches.length, 0);
  assert.equal(h.sends.length, 0);
  assert.equal(h.locations.length, 0);
});

test('HTTP timeout reports failure so the request cannot remain stuck', () => {
  const h = harness();
  const responses = [];
  h.api.xhrRequest('https://example.invalid', 'GET', response => responses.push(response));
  assert.equal(h.requests[0].timeout, 15000);
  h.requests[0].ontimeout();
  assert.deepEqual(responses, [null]);
  assert.equal(h.timers.length, 0);
});

test('manual HTTP deadline aborts engines without native timeout events and reports once', () => {
  const h = harness();
  const responses = [];
  h.api.xhrRequest('https://example.invalid', 'GET', response => responses.push(response));
  h.timers.shift()();
  assert.ok(h.requests[0].aborted);
  h.requests[0].status = 200;
  h.requests[0].responseText = 'late response';
  h.requests[0].onload();
  assert.deepEqual(responses, [null]);
});
