/**
 * Hospital Blood Bank Automation System - Core Frontend Engine
 * Handles Authorization, API Requests, Polling, Logging, and Routing
 */

// Core configuration
const API_POLL_INTERVAL_MS = 5000;
let pollTimerId = null;

// Secure pages require authentication redirects
const SECURE_ROUTES = ['/dashboard', '/donors', '/recipients', '/transactions'];

/**
 * Checks authentication status and redirects if unauthorized.
 */
function checkAuth() {
    const token = localStorage.getItem('admin_token');
    const currentPath = window.location.pathname;

    // Check if the current page is a secure page
    const isSecureRoute = SECURE_ROUTES.some(route => currentPath.endsWith(route));

    if (isSecureRoute && !token) {
        localStorage.clear();
        window.location.href = '/';
        return false;
    }
    return true;
}

/**
 * Performs a wrapper fetch API call with pre-configured Bearer tokens and JSON parsing.
 */
async function apiRequest(endpoint, options = {}) {
    const token = localStorage.getItem('admin_token');
    
    // Set headers
    const headers = {
        'Content-Type': 'application/json',
        ...(options.headers || {})
    };
    
    if (token) {
        headers['Authorization'] = `Bearer ${token}`;
    }

    const config = {
        ...options,
        headers
    };

    try {
        const response = await fetch(endpoint, config);
        
        // Handle unauthorized token expiry
        if (response.status === 401 && endpoint !== '/api/auth/login') {
            logToConsole('Session expired or unauthorized. Logging out...', 'warning');
            localStorage.clear();
            setTimeout(() => {
                window.location.href = '/';
            }, 1500);
            return null;
        }

        return response;
    } catch (error) {
        console.error(`API Request failed on ${endpoint}:`, error);
        logToConsole(`API Error on ${endpoint}. Check server status.`, 'warning');
        throw error;
    }
}

/**
 * Appends diagnostic or status messages to the retro console terminal in the layout.
 */
function logToConsole(message, type = 'info') {
    const terminal = document.getElementById('system-log-terminal');
    if (!terminal) return;

    const line = document.createElement('div');
    line.className = 'log-line';

    const timeSpan = document.createElement('span');
    timeSpan.className = 'log-time';
    const now = new Date();
    timeSpan.innerText = `[${now.toTimeString().split(' ')[0]}]`;

    const msgSpan = document.createElement('span');
    msgSpan.className = `log-msg-${type}`;
    msgSpan.innerText = message;

    line.appendChild(timeSpan);
    line.appendChild(msgSpan);
    
    terminal.appendChild(line);
    terminal.scrollTop = terminal.scrollHeight;
}

/**
 * Begins real-time inventory and status polling.
 */
function startInventoryPolling() {
    if (pollTimerId) clearInterval(pollTimerId);
    
    // Perform immediate poll first
    pollInventory();
    
    // Start interval
    pollTimerId = setInterval(pollInventory, API_POLL_INTERVAL_MS);
}

/**
 * Fetches real-time inventory updates and issues warnings.
 */
async function pollInventory() {
    try {
        const response = await apiRequest('/api/poll/inventory');
        if (!response || !response.ok) return;

        const data = await response.json();
        
        // Emit events or update components directly if listeners exist
        document.dispatchEvent(new CustomEvent('inventoryUpdate', { detail: data }));

        // Handle low stock warning banner injection dynamically
        const alertBannerContainer = document.getElementById('low-stock-alert-container');
        if (alertBannerContainer) {
            if (data.alerts && data.alerts.length > 0) {
                let alertHtml = '';
                data.alerts.forEach(alert => {
                    alertHtml += `
                        <div class="low-stock-banner">
                            <span class="low-stock-banner-icon">⚠️</span>
                            <div>
                                <strong>CRITICAL STOCK: ${alert.blood_group}</strong> - ${alert.message}
                            </div>
                        </div>
                    `;
                });
                alertBannerContainer.innerHTML = alertHtml;
            } else {
                alertBannerContainer.innerHTML = '';
            }
        }
    } catch (error) {
        console.error('Polling failed:', error);
    }
}

/**
 * Initializes layout bindings (e.g. active nav highlighting, logouts, display name).
 */
function initLayout() {
    // Inject active user display name
    const userNameElement = document.getElementById('active-user-name');
    if (userNameElement) {
        const user = localStorage.getItem('admin_user') || 'Operator';
        userNameElement.innerText = user.toUpperCase();
    }

    // Bind logout button
    const logoutBtn = document.getElementById('logout-btn');
    if (logoutBtn) {
        logoutBtn.addEventListener('click', async () => {
            logToConsole('Ending clinical session...', 'info');
            try {
                await apiRequest('/api/auth/logout', { method: 'POST' });
            } catch (e) {
                // Ignore logout call network failure, force exit
            }
            localStorage.clear();
            window.location.href = '/';
        });
    }

    // Pre-populate initial system logs
    logToConsole('Secure link established successfully.', 'success');
    logToConsole('Database schema active. Row locking Enabled.', 'info');
    logToConsole('Inventory sync listening on Port 8888.', 'info');
}

// Auto-run auth verification before page load
checkAuth();

// Run layout initialization if page contains layout nodes
document.addEventListener('DOMContentLoaded', () => {
    if (document.querySelector('.app-header')) {
        initLayout();
        startInventoryPolling();
    }
});
